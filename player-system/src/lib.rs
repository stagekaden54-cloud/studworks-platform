//! Player identity and lifecycle primitives for Studworks.

use std::collections::HashMap;

use serde::{Deserialize, Serialize};
use studworks_engine_core::{Entity, Part, Transform, World, WorldError};

#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
pub struct PlayerId(u64);

impl PlayerId {
    pub const fn new(value: u64) -> Option<Self> {
        if value == 0 {
            None
        } else {
            Some(Self(value))
        }
    }

    pub const fn get(self) -> u64 {
        self.0
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct TeamId(u64);

impl TeamId {
    pub const fn new(value: u64) -> Option<Self> {
        if value == 0 {
            None
        } else {
            Some(Self(value))
        }
    }

    pub const fn get(self) -> u64 {
        self.0
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlayerStatus {
    Connected,
    Disconnecting,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlayerError {
    InvalidId,
    InvalidUsername,
    DuplicatePlayer,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CharacterError {
    UnknownPlayer,
    PlayerDisconnecting,
    World(WorldError),
}

#[derive(Clone, Debug, PartialEq)]
pub struct Player {
    id: PlayerId,
    username: String,
    character: Option<Entity>,
    team: Option<TeamId>,
    respawn_transform: Option<Transform>,
    status: PlayerStatus,
    health: f32,
    shirt: [u8; 3],
    pants: [u8; 3],
}

impl Player {
    pub fn new(id: PlayerId, username: impl Into<String>) -> Result<Self, PlayerError> {
        let username = username.into();
        if !valid_username(&username) {
            return Err(PlayerError::InvalidUsername);
        }

        Ok(Self {
            id,
            username,
            character: None,
            team: None,
            respawn_transform: None,
            status: PlayerStatus::Connected,
            health: 1.0,
            shirt: [13, 105, 172],
            pants: [164, 189, 71],
        })
    }

    pub const fn id(&self) -> PlayerId {
        self.id
    }

    pub fn username(&self) -> &str {
        &self.username
    }

    pub const fn character(&self) -> Option<Entity> {
        self.character
    }

    pub const fn team(&self) -> Option<TeamId> {
        self.team
    }

    pub const fn status(&self) -> PlayerStatus {
        self.status
    }

    pub fn respawn_transform(&self) -> Option<&Transform> {
        self.respawn_transform.as_ref()
    }

    pub fn set_character(&mut self, character: Option<Entity>) {
        self.character = character;
    }

    pub fn set_team(&mut self, team: Option<TeamId>) {
        self.team = team;
    }

    pub fn set_respawn_transform(&mut self, transform: Option<Transform>) {
        self.respawn_transform = transform;
    }

    pub fn begin_disconnect(&mut self) {
        self.status = PlayerStatus::Disconnecting;
        self.character = None;
    }

    /// Health in 0.0..=1.0. The server owns this value.
    pub fn health(&self) -> f32 {
        self.health
    }

    /// Apply server-authoritative damage or healing.
    pub fn set_health(&mut self, health: f32) {
        if health.is_finite() {
            self.health = health.clamp(0.0, 1.0);
        }
    }

    /// Classic shirt color.
    pub fn shirt(&self) -> [u8; 3] {
        self.shirt
    }

    /// Classic pants color.
    pub fn pants(&self) -> [u8; 3] {
        self.pants
    }

    /// Set Classic clothing colors.
    pub fn set_clothing(&mut self, shirt: [u8; 3], pants: [u8; 3]) {
        self.shirt = shirt;
        self.pants = pants;
    }
}

#[derive(Debug, Default)]
pub struct PlayerDirectory {
    players: HashMap<PlayerId, Player>,
}

impl PlayerDirectory {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn insert(&mut self, player: Player) -> Result<(), PlayerError> {
        if self.players.contains_key(&player.id()) {
            return Err(PlayerError::DuplicatePlayer);
        }
        self.players.insert(player.id(), player);
        Ok(())
    }

    pub fn get(&self, id: PlayerId) -> Option<&Player> {
        self.players.get(&id)
    }

    pub fn get_mut(&mut self, id: PlayerId) -> Option<&mut Player> {
        self.players.get_mut(&id)
    }

    pub fn remove(&mut self, id: PlayerId) -> Option<Player> {
        self.players.remove(&id)
    }

    pub fn len(&self) -> usize {
        self.players.len()
    }

    pub fn is_empty(&self) -> bool {
        self.players.is_empty()
    }

    pub fn iter(&self) -> impl Iterator<Item = &Player> {
        self.players.values()
    }

    pub fn spawn_character(
        &mut self,
        world: &mut World,
        player_id: PlayerId,
    ) -> Result<Entity, CharacterError> {
        let player = self
            .players
            .get_mut(&player_id)
            .ok_or(CharacterError::UnknownPlayer)?;

        if player.status == PlayerStatus::Disconnecting {
            return Err(CharacterError::PlayerDisconnecting);
        }

        if let Some(previous) = player.character.take() {
            world.despawn(previous);
        }

        let transform = player.respawn_transform.unwrap_or_default();
        let name = format!("{}_Character", player.username);
        let entity = world
            .spawn_part(Part::new(name, false), transform)
            .map_err(CharacterError::World)?;

        player.character = Some(entity);
        Ok(entity)
    }

    pub fn despawn_character(&mut self, world: &mut World, player_id: PlayerId) -> bool {
        let Some(player) = self.players.get_mut(&player_id) else {
            return false;
        };

        let Some(entity) = player.character.take() else {
            return false;
        };

        world.despawn(entity)
    }
}

fn valid_username(value: &str) -> bool {
    (3..=20).contains(&value.len())
        && value
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || byte == b'_')
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn new_players_start_at_full_health() {
        let player = Player::new(PlayerId::new(1).unwrap(), "Ada").unwrap();
        assert_eq!(player.health(), 1.0);
        assert_eq!(player.shirt(), [13, 105, 172]);
    }

    #[test]
    fn health_is_clamped_and_server_owned() {
        let mut player = Player::new(PlayerId::new(1).unwrap(), "Ada").unwrap();
        player.set_health(0.4);
        assert!((player.health() - 0.4).abs() < f32::EPSILON);
        player.set_health(8.0);
        assert_eq!(player.health(), 1.0);
        player.set_health(f32::NAN);
        assert_eq!(player.health(), 1.0);
    }
}
