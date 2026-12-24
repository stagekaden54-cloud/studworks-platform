//! LAN join client (QUIC). `--join` opens the windowed play session.
//! `--join-smoke` keeps the short console handshake used by tests.

use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::thread;
use std::time::Duration;

use studworks_net_proto::{ClientMessage, ClientPlatform, ClientView, WireEnvelope};
use studworks_net_transport::{connect, send_client, FrameReader};
use studworks_rendering::{
    run_windowed_play, HudPlatformBadge, PlayBridge, PlayCharacter, PlayRosterEntry,
};

fn required_join_token() -> String {
    std::env::var("STUDWORKS_JOIN_TOKEN")
        .expect("set STUDWORKS_JOIN_TOKEN to the server's shared join token")
}

fn characters_from_view(view: &ClientView) -> Vec<PlayCharacter> {
    view.characters()
        .into_iter()
        .map(|character| PlayCharacter {
            player_id: character.player_id.get(),
            position: character.transform.position,
            is_local: view.local_player == Some(character.player_id),
        })
        .collect()
}

fn roster_from_view(view: &ClientView) -> Vec<PlayRosterEntry> {
    view.roster
        .iter()
        .map(|entry| PlayRosterEntry {
            username: entry.username.clone(),
            badge: match entry.platform {
                ClientPlatform::Windows => HudPlatformBadge::Windows,
                ClientPlatform::Ios => HudPlatformBadge::Ios,
                _ => HudPlatformBadge::None,
            },
        })
        .collect()
}

pub fn run_join(addr: &str, username: &str) {
    let addr: std::net::SocketAddr = addr.parse().expect("host:port");
    let join_token = required_join_token();
    let username = username.to_string();
    println!("connecting to {addr} as {username}");

    let play = Arc::new(PlayBridge::new());
    let stop = Arc::new(AtomicBool::new(false));
    let net_play = Arc::clone(&play);
    let net_stop = Arc::clone(&stop);

    let network = thread::spawn(move || {
        let rt = tokio::runtime::Runtime::new().expect("tokio");
        rt.block_on(run_network_session(
            addr, username, join_token, net_play, net_stop,
        ));
    });

    run_windowed_play(Arc::clone(&play));
    stop.store(true, Ordering::SeqCst);
    let _ = network.join();
}

async fn run_network_session(
    addr: std::net::SocketAddr,
    username: String,
    join_token: String,
    play: Arc<PlayBridge>,
    stop: Arc<AtomicBool>,
) {
    play.set_status(format!("Connecting to {addr}"));
    let connected = connect(addr).await;
    let (_conn, mut send, mut recv) = match connected {
        Ok(parts) => parts,
        Err(error) => {
            play.set_status(format!("Connect failed: {error}"));
            return;
        }
    };

    if send_client(
        &mut send,
        ClientMessage::Join {
            username,
            join_token,
            platform: ClientPlatform::current(),
        },
    )
    .await
    .is_err()
    {
        play.set_status("Join send failed");
        return;
    }
    if send_client(&mut send, ClientMessage::RequestCharacter)
        .await
        .is_err()
    {
        play.set_status("Character request failed");
        return;
    }

    play.set_status("Joined");
    let mut view = ClientView::default();
    let mut reader = FrameReader::new();
    let mut last_input = tokio::time::Instant::now() - Duration::from_millis(50);

    while !stop.load(Ordering::SeqCst) {
        tokio::select! {
            result = reader.next_envelope(&mut recv) => {
                match result {
                    Ok(Some(WireEnvelope::Server(msg))) => {
                        view.apply(&msg);
                        if let Some(reason) = view.join_rejected {
                            play.set_status(format!("Join rejected: {reason:?}"));
                            break;
                        }
                        play.set_characters(characters_from_view(&view));
                        play.set_roster(roster_from_view(&view));
                        play.set_chat(view.chat.clone());
                        if view.local_character().is_some() {
                            play.set_status("Playing");
                        }
                    }
                    Ok(Some(_)) => {}
                    Ok(None) => {
                        play.set_status("Server closed the connection");
                        break;
                    }
                    Err(error) => {
                        play.set_status(format!("Receive failed: {error}"));
                        break;
                    }
                }
            }
            _ = tokio::time::sleep(Duration::from_millis(16)) => {
                if play.leave_requested() {
                    break;
                }
                if play.take_reset()
                    && send_client(&mut send, ClientMessage::ResetCharacter)
                        .await
                        .is_err()
                {
                    play.set_status("Reset send failed");
                    break;
                }
                if let Some(text) = play.take_chat() {
                    if send_client(&mut send, ClientMessage::Chat { text })
                        .await
                        .is_err()
                    {
                        play.set_status("Chat send failed");
                        break;
                    }
                }
                if last_input.elapsed() >= Duration::from_millis(50) {
                    let controls = play.take_controls();
                    if send_client(
                        &mut send,
                        ClientMessage::Input {
                            move_x: controls.move_x,
                            move_z: controls.move_z,
                            jump: controls.jump,
                        },
                    )
                    .await
                    .is_err()
                    {
                        play.set_status("Input send failed");
                        break;
                    }
                    last_input = tokio::time::Instant::now();
                }
            }
        }
    }

    let _ = send_client(&mut send, ClientMessage::Leave).await;
}

pub fn run_join_smoke(addr: &str, username: &str) {
    let addr: std::net::SocketAddr = addr.parse().expect("host:port");
    let join_token = required_join_token();
    println!("connecting to {addr} as {username}");
    let rt = tokio::runtime::Runtime::new().expect("tokio");
    rt.block_on(async move {
        let (_conn, mut send, mut recv) = connect(addr).await.expect("connect");
        send_client(
            &mut send,
            ClientMessage::Join {
                username: username.to_string(),
                join_token,
                platform: ClientPlatform::current(),
            },
        )
        .await
        .expect("join");
        send_client(&mut send, ClientMessage::RequestCharacter)
            .await
            .expect("request character");

        for _ in 0..10 {
            send_client(
                &mut send,
                ClientMessage::Input {
                    move_x: 1.0,
                    move_z: 0.0,
                    jump: false,
                },
            )
            .await
            .expect("input");
            tokio::time::sleep(Duration::from_millis(50)).await;
        }
        tokio::time::sleep(Duration::from_millis(800)).await;
        send_client(
            &mut send,
            ClientMessage::Input {
                move_x: 0.0,
                move_z: 0.0,
                jump: true,
            },
        )
        .await
        .expect("jump");
        send_client(
            &mut send,
            ClientMessage::Input {
                move_x: 0.0,
                move_z: 0.0,
                jump: false,
            },
        )
        .await
        .expect("stop");

        let mut view = ClientView::default();
        let mut reader = FrameReader::new();
        let mut peak_y = f32::NEG_INFINITY;
        let deadline = std::time::Instant::now() + Duration::from_secs(2);
        while std::time::Instant::now() < deadline {
            tokio::select! {
                result = reader.next_envelope(&mut recv) => {
                    match result {
                        Ok(Some(WireEnvelope::Server(msg))) => {
                            println!("server: {msg:?}");
                            view.apply(&msg);
                            if let Some(character) = view.local_character() {
                                peak_y = peak_y.max(character.transform.position[1]);
                            }
                        }
                        Ok(Some(_)) => {}
                        Ok(None) => break,
                        Err(e) => {
                            eprintln!("recv: {e}");
                            break;
                        }
                    }
                }
                _ = tokio::time::sleep(Duration::from_millis(50)) => {}
            }
        }
        let _ = send_client(&mut send, ClientMessage::Leave).await;
        let local = view.local_character().map(|character| character.transform);
        println!(
            "join session done: local={:?} parts={} transform={:?} peak_y={peak_y}",
            view.local_player,
            view.parts.len(),
            local
        );
    });
}
