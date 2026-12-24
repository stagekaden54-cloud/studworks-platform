//! Clean-room session protocol for Studworks.

mod codec;

use std::collections::HashMap;

use serde::{Deserialize, Serialize};
use studworks_engine_core::{Entity, Transform, World};
use studworks_physics::PhysicsWorld;
use studworks_player_system::{Player, PlayerDirectory, PlayerError, PlayerId};

pub use codec::{encode, try_decode, CodecError, WireEnvelope};

pub const TICK_HZ: f32 = 20.0;
pub const INTEREST_RADIUS: f32 = 120.0;
pub const MAX_INPUTS_PER_SEC: u32 = 30;

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub enum ClientMessage {
    Join {
        username: String,
        join_token: String,
    },
    RequestCharacter,
    Input {
        move_x: f32,
        move_z: f32,
        jump: bool,
    },
    Leave,
}

/// One character entry inside a late-join snapshot.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct CharacterSnapshot {
    pub player_id: PlayerId,
    pub entity: Entity,
    pub transform: Transform,
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub enum ServerMessage {
    JoinAccepted {
        player_id: PlayerId,
    },
    JoinRejected {
        reason: JoinRejectReason,
    },
    /// Full character set for a late joiner (directed to that player only).
    WorldSnapshot {
        characters: Vec<CharacterSnapshot>,
    },
    CharacterSpawned {
        player_id: PlayerId,
        entity: Entity,
        transform: Transform,
    },
    CharacterDespawned {
        player_id: PlayerId,
        entity: Entity,
    },
    TransformUpdated {
        entity: Entity,
        transform: Transform,
    },
    PlayerLeft {
        player_id: PlayerId,
    },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub enum JoinRejectReason {
    InvalidPlayerId,
    InvalidUsername,
    DuplicatePlayer,
    Unauthorized,
}

impl From<PlayerError> for JoinRejectReason {
    fn from(value: PlayerError) -> Self {
        match value {
            PlayerError::InvalidId => JoinRejectReason::InvalidPlayerId,
            PlayerError::InvalidUsername => JoinRejectReason::InvalidUsername,
            PlayerError::DuplicatePlayer => JoinRejectReason::DuplicatePlayer,
        }
    }
}

#[derive(Clone, Copy, Debug, Default)]
struct PlayerInput {
    move_x: f32,
    move_z: f32,
    jump: bool,
}

#[derive(Debug, Default)]
struct RateWindow {
    count: u32,
    elapsed: f32,
}

pub struct Session {
    world: World,
    players: PlayerDirectory,
    physics: PhysicsWorld,
    inputs: HashMap<PlayerId, PlayerInput>,
    rates: HashMap<PlayerId, RateWindow>,
    outbound: Vec<(Option<PlayerId>, ServerMessage)>,
    interest_radius: f32,
}

impl Default for Session {
    fn default() -> Self {
        Self {
            world: World::new(),
            players: PlayerDirectory::new(),
            physics: PhysicsWorld::new(),
            inputs: HashMap::new(),
            rates: HashMap::new(),
            outbound: Vec::new(),
            interest_radius: INTEREST_RADIUS,
        }
    }
}

impl Session {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn world(&self) -> &World {
        &self.world
    }

    pub fn players(&self) -> &PlayerDirectory {
        &self.players
    }

    pub fn handle(&mut self, from: PlayerId, message: ClientMessage) {
        match message {
            ClientMessage::Join { username, .. } => self.handle_join(from, username),
            ClientMessage::RequestCharacter => self.handle_request_character(from),
            ClientMessage::Input {
                move_x,
                move_z,
                jump,
            } => self.handle_input(from, move_x, move_z, jump),
            ClientMessage::Leave => self.handle_leave(from),
        }
    }

    pub fn tick(&mut self, dt: f32) {
        if !dt.is_finite() || dt <= 0.0 {
            return;
        }

        for window in self.rates.values_mut() {
            window.elapsed += dt;
            if window.elapsed >= 1.0 {
                window.elapsed = 0.0;
                window.count = 0;
            }
        }

        let ids: Vec<PlayerId> = self.players.iter().map(|p| p.id()).collect();
        for player_id in &ids {
            let input = self.inputs.get(player_id).copied().unwrap_or_default();
            self.physics
                .set_character_input(*player_id, input.move_x, input.move_z, input.jump);
            if let Some(stored) = self.inputs.get_mut(player_id) {
                stored.jump = false;
            }
        }

        self.physics.step(dt);

        for player_id in ids {
            let Some(player) = self.players.get(player_id) else {
                continue;
            };
            let Some(entity) = player.character() else {
                continue;
            };
            let Some(next) = self.physics.character_transform(player_id) else {
                continue;
            };
            let prev = self.world.transform(entity).copied().unwrap_or_default();
            if next.position != prev.position && next.is_finite() {
                self.world.set_transform(entity, next);
                self.push_transform_interested(entity, next, player_id);
            }
        }
    }

    pub fn drain_outbound(&mut self) -> Vec<(Option<PlayerId>, ServerMessage)> {
        std::mem::take(&mut self.outbound)
    }

    fn push(&mut self, target: Option<PlayerId>, message: ServerMessage) {
        self.outbound.push((target, message));
    }

    /// Builds the current character set for a late joiner (excludes `except`).
    fn character_snapshot(&self, except: PlayerId) -> Vec<CharacterSnapshot> {
        self.players
            .iter()
            .filter_map(|p| {
                let player_id = p.id();
                if player_id == except {
                    return None;
                }
                let entity = p.character()?;
                let transform = self.world.transform(entity).copied()?;
                Some(CharacterSnapshot {
                    player_id,
                    entity,
                    transform,
                })
            })
            .collect()
    }

    fn push_transform_interested(&mut self, entity: Entity, transform: Transform, owner: PlayerId) {
        let origin = transform.position;
        let radius_sq = self.interest_radius * self.interest_radius;
        let msg = ServerMessage::TransformUpdated { entity, transform };

        self.push(Some(owner), msg.clone());

        let observers: Vec<(PlayerId, [f32; 3])> = self
            .players
            .iter()
            .filter_map(|p| {
                let id = p.id();
                if id == owner {
                    return None;
                }
                let entity = p.character()?;
                let pos = self.world.transform(entity)?.position;
                Some((id, pos))
            })
            .collect();

        for (observer, pos) in observers {
            let dx = pos[0] - origin[0];
            let dy = pos[1] - origin[1];
            let dz = pos[2] - origin[2];
            if dx * dx + dy * dy + dz * dz <= radius_sq {
                self.push(Some(observer), msg.clone());
            }
        }
    }

    fn handle_join(&mut self, from: PlayerId, username: String) {
        let player = match Player::new(from, username) {
            Ok(player) => player,
            Err(err) => {
                self.push(
                    Some(from),
                    ServerMessage::JoinRejected { reason: err.into() },
                );
                return;
            }
        };

        if let Err(err) = self.players.insert(player) {
            self.push(
                Some(from),
                ServerMessage::JoinRejected { reason: err.into() },
            );
            return;
        }

        self.inputs.insert(from, PlayerInput::default());
        self.rates.insert(from, RateWindow::default());
        self.push(Some(from), ServerMessage::JoinAccepted { player_id: from });

        // Late join: send every character already in the session.
        let characters = self.character_snapshot(from);
        if !characters.is_empty() {
            self.push(Some(from), ServerMessage::WorldSnapshot { characters });
        }
    }

    fn handle_request_character(&mut self, from: PlayerId) {
        if let Ok(entity) = self.players.spawn_character(&mut self.world, from) {
            let transform = self.world.transform(entity).copied().unwrap_or_default();
            self.physics.spawn_character(from, &transform);
            if let Some(phys_t) = self.physics.character_transform(from) {
                self.world.set_transform(entity, phys_t);
            }
            let transform = self.world.transform(entity).copied().unwrap_or(transform);
            self.push(
                None,
                ServerMessage::CharacterSpawned {
                    player_id: from,
                    entity,
                    transform,
                },
            );
        }
    }

    fn handle_input(&mut self, from: PlayerId, move_x: f32, move_z: f32, jump: bool) {
        if self.players.get(from).is_none() {
            return;
        }
        if !move_x.is_finite() || !move_z.is_finite() {
            return;
        }

        let window = self.rates.entry(from).or_default();
        if window.count >= MAX_INPUTS_PER_SEC {
            return;
        }
        window.count += 1;

        // Keep a pending jump until the next tick. Clients send jump on the
        // press edge, then immediately send later packets with jump=false.
        let jump = jump
            || self
                .inputs
                .get(&from)
                .map(|input| input.jump)
                .unwrap_or(false);
        self.inputs.insert(
            from,
            PlayerInput {
                move_x,
                move_z,
                jump,
            },
        );
    }

    fn handle_leave(&mut self, from: PlayerId) {
        if let Some(player) = self.players.get(from) {
            if let Some(entity) = player.character() {
                self.players.despawn_character(&mut self.world, from);
                self.physics.remove_character(from);
                self.push(
                    None,
                    ServerMessage::CharacterDespawned {
                        player_id: from,
                        entity,
                    },
                );
            }
        }

        self.inputs.remove(&from);
        self.rates.remove(&from);
        self.physics.remove_character(from);

        if self.players.remove(from).is_some() {
            self.push(None, ServerMessage::PlayerLeft { player_id: from });
        }
    }
}

/// One replicated character visible to a client.
#[derive(Clone, Debug, PartialEq)]
pub struct VisibleCharacter {
    pub player_id: PlayerId,
    pub transform: Transform,
}

#[derive(Debug, Default)]
pub struct ClientView {
    pub local_player: Option<PlayerId>,
    pub join_rejected: Option<JoinRejectReason>,
    pub parts: HashMap<Entity, VisibleCharacter>,
}

impl ClientView {
    pub fn apply(&mut self, message: &ServerMessage) {
        match message {
            ServerMessage::JoinAccepted { player_id } => {
                self.local_player = Some(*player_id);
                self.join_rejected = None;
            }
            ServerMessage::JoinRejected { reason } => {
                self.join_rejected = Some(*reason);
            }
            ServerMessage::WorldSnapshot { characters } => {
                for entry in characters {
                    self.parts.insert(
                        entry.entity,
                        VisibleCharacter {
                            player_id: entry.player_id,
                            transform: entry.transform,
                        },
                    );
                }
            }
            ServerMessage::CharacterSpawned {
                player_id,
                entity,
                transform,
            } => {
                self.parts.insert(
                    *entity,
                    VisibleCharacter {
                        player_id: *player_id,
                        transform: *transform,
                    },
                );
            }
            ServerMessage::CharacterDespawned { entity, .. } => {
                self.parts.remove(entity);
            }
            ServerMessage::TransformUpdated { entity, transform } => {
                if let Some(entry) = self.parts.get_mut(entity) {
                    entry.transform = *transform;
                }
            }
            ServerMessage::PlayerLeft { player_id } => {
                self.parts
                    .retain(|_, character| character.player_id != *player_id);
            }
        }
    }

    /// Characters currently known to this client, local player first.
    pub fn characters(&self) -> Vec<VisibleCharacter> {
        let mut characters: Vec<VisibleCharacter> = self.parts.values().cloned().collect();
        characters.sort_by_key(|character| {
            (
                self.local_player != Some(character.player_id),
                character.player_id,
            )
        });
        characters
    }

    pub fn local_character(&self) -> Option<&VisibleCharacter> {
        let local = self.local_player?;
        self.parts
            .values()
            .find(|character| character.player_id == local)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn id(value: u64) -> PlayerId {
        PlayerId::new(value).unwrap()
    }

    #[test]
    fn late_joiner_receives_world_snapshot() {
        let mut session = Session::new();
        let first = id(1);
        let second = id(2);

        session.handle(
            first,
            ClientMessage::Join {
                username: "First".into(),
                join_token: "test-token".into(),
            },
        );
        session.handle(first, ClientMessage::RequestCharacter);
        let _ = session.drain_outbound();

        session.handle(
            second,
            ClientMessage::Join {
                username: "Second".into(),
                join_token: "test-token".into(),
            },
        );

        let mut snapshots = 0;
        let mut snapshot_chars = 0;
        for (target, msg) in session.drain_outbound() {
            if let ServerMessage::WorldSnapshot { characters } = msg {
                assert_eq!(target, Some(second));
                snapshots += 1;
                snapshot_chars = characters.len();
                assert_eq!(characters[0].player_id, first);
            }
        }
        assert_eq!(snapshots, 1);
        assert_eq!(snapshot_chars, 1);
    }

    #[test]
    fn empty_session_join_has_no_snapshot() {
        let mut session = Session::new();
        let first = id(9);
        session.handle(
            first,
            ClientMessage::Join {
                username: "OnlyOne".into(),
                join_token: "test-token".into(),
            },
        );
        let has_snapshot = session
            .drain_outbound()
            .into_iter()
            .any(|(_, msg)| matches!(msg, ServerMessage::WorldSnapshot { .. }));
        assert!(!has_snapshot);
    }

    #[test]
    fn client_view_tracks_spawned_character_and_server_transform() {
        let mut session = Session::new();
        let local = id(1);
        let mut view = ClientView::default();

        session.handle(
            local,
            ClientMessage::Join {
                username: "Local".into(),
                join_token: "test-token".into(),
            },
        );
        session.handle(local, ClientMessage::RequestCharacter);
        for (target, message) in session.drain_outbound() {
            if target.is_none() || target == Some(local) {
                view.apply(&message);
            }
        }

        let spawned = view.local_character().expect("local character").transform;
        session.handle(
            local,
            ClientMessage::Input {
                move_x: 1.0,
                move_z: 0.0,
                jump: false,
            },
        );
        for _ in 0..20 {
            session.tick(0.05);
        }
        for (target, message) in session.drain_outbound() {
            if target.is_none() || target == Some(local) {
                view.apply(&message);
            }
        }

        let moved = view.local_character().expect("local character").transform;
        assert!(
            moved.position[0] > spawned.position[0] + 0.5,
            "server-authoritative walk should move +X, spawned={} moved={}",
            spawned.position[0],
            moved.position[0]
        );
        assert_eq!(view.characters().len(), 1);
    }

    #[test]
    fn client_view_tracks_server_jump() {
        let mut session = Session::new();
        let local = id(1);
        let mut view = ClientView::default();

        session.handle(
            local,
            ClientMessage::Join {
                username: "Local".into(),
                join_token: "test-token".into(),
            },
        );
        session.handle(local, ClientMessage::RequestCharacter);
        for _ in 0..30 {
            session.tick(0.05);
        }
        for (target, message) in session.drain_outbound() {
            if target.is_none() || target == Some(local) {
                view.apply(&message);
            }
        }

        let grounded = view.local_character().expect("local character").transform;
        session.handle(
            local,
            ClientMessage::Input {
                move_x: 0.0,
                move_z: 0.0,
                jump: true,
            },
        );
        let mut peak_y = grounded.position[1];
        for _ in 0..12 {
            session.tick(0.05);
            for (target, message) in session.drain_outbound() {
                if target.is_none() || target == Some(local) {
                    view.apply(&message);
                }
            }
            peak_y = peak_y.max(
                view.local_character()
                    .expect("local character")
                    .transform
                    .position[1],
            );
        }

        assert!(
            peak_y > grounded.position[1] + 0.4,
            "server-authoritative jump should raise Y, grounded={} peak={}",
            grounded.position[1],
            peak_y
        );
    }

    #[test]
    fn jump_survives_a_later_input_before_the_next_tick() {
        let mut session = Session::new();
        let local = id(1);
        let mut view = ClientView::default();

        session.handle(
            local,
            ClientMessage::Join {
                username: "Local".into(),
                join_token: "test-token".into(),
            },
        );
        session.handle(local, ClientMessage::RequestCharacter);
        for _ in 0..30 {
            session.tick(0.05);
        }
        for (target, message) in session.drain_outbound() {
            if target.is_none() || target == Some(local) {
                view.apply(&message);
            }
        }

        let grounded = view.local_character().expect("local character").transform;
        session.handle(
            local,
            ClientMessage::Input {
                move_x: 0.0,
                move_z: 0.0,
                jump: true,
            },
        );
        session.handle(
            local,
            ClientMessage::Input {
                move_x: 0.0,
                move_z: 0.0,
                jump: false,
            },
        );

        let mut peak_y = grounded.position[1];
        for _ in 0..12 {
            session.tick(0.05);
            for (target, message) in session.drain_outbound() {
                if target.is_none() || target == Some(local) {
                    view.apply(&message);
                }
            }
            peak_y = peak_y.max(
                view.local_character()
                    .expect("local character")
                    .transform
                    .position[1],
            );
        }

        assert!(
            peak_y > grounded.position[1] + 0.4,
            "jump press must survive a later packet in the same tick, grounded={} peak={}",
            grounded.position[1],
            peak_y
        );
    }

    #[test]
    fn client_view_records_join_rejection() {
        let mut view = ClientView::default();
        view.apply(&ServerMessage::JoinRejected {
            reason: JoinRejectReason::Unauthorized,
        });
        assert_eq!(view.join_rejected, Some(JoinRejectReason::Unauthorized));
        assert!(view.local_player.is_none());
    }
}
