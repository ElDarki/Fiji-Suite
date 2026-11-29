#pragma once

// libobs types, declared rather than included (the app layer keeps libobs out of its headers)
struct obs_data;
typedef struct obs_data obs_data_t;

// The plugin's events and requests, shared by obs-websocket clients, the local deck server and the bot link
// (src/bridge/, which translates them into the bridge contract). Implemented in obs-websocket.cpp.

// Sends an event to OBS WebSocket clients, the deck pages and the bot, whichever are there.
void fiji_emit_event(const char *event, obs_data_t *data);
// True when someone would receive an event, so callers can skip building one otherwise.
bool fiji_events_wanted();
// Runs a request by name. False when there is no such request.
bool fiji_call_request(const char *name, obs_data_t *request, obs_data_t *response);

// The bot link's state machine (src/state/), for views that show the link or disable Twitch-only controls; null
// before OBS has finished loading. And the address setter. Both live in fiji-suite.cpp, the plugin's composition.
#include <QString>
namespace fiji::state {
class LinkStateMachine;
}
fiji::state::LinkStateMachine *fiji_link_state();
void fiji_set_bot_address(const QString &address);

// Runs a command through the plugin's dispatcher and returns its result (for the request table). Fails with
// "not available" before OBS has loaded the plugin. Lives in fiji-suite.cpp.
#include "../controller/command.hpp"
fiji::controller::CommandResult fiji_command(const fiji::controller::Command &command);
// Hands one of the plugin's events to its core (the output state machine). Lives in fiji-suite.cpp.
void fiji_core_event(const char *event, obs_data_t *data);
