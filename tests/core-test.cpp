// Tests for the MVC + State core with Qt Core only (no OBS): the link state machine, the command dispatcher, the
// bridge envelope and the bridge ACL driven through a fake ObsApi.
//   cmake --build build_x86_64 --target fiji-core-test && ctest --test-dir build_x86_64 -R core

#include "../src/bridge/bridge-acl.hpp"
#include <memory>
#include "../src/bridge/catalogue.hpp"
#include "../src/bridge/envelope.hpp"
#include "../src/controller/command-dispatcher.hpp"
#include "../src/controller/deck-controller.hpp"
#include "../src/model/deck-model.hpp"
#include "../src/model/local-store.hpp"
#include "../src/obs/deck-port.hpp"
#include "../src/state/deck-keys.hpp"
#include "../src/state/deck-toggles.hpp"
#include "../src/controller/obs-command-handler.hpp"
#include "../src/controller/output-controller.hpp"
#include "../src/model/output-targets.hpp"
#include "../src/model/theme-files.hpp"
#include "../src/model/release-version.hpp"
#include "../src/controller/update-checker.hpp"
#include "../src/controller/output-sequencer.hpp"
#include "../src/obs/startable-port.hpp"
#include "../src/obs/update-port.hpp"
#include "../src/obs/output-port.hpp"
#include "../src/state/output-states.hpp"
#include "../src/obs/obs-api.hpp"
#include "../src/state/link-state.hpp"
#include "../src/model/data.hpp"
#include "../src/model/output-info.hpp"
#include "../src/model/item-transform.hpp"
#include "../src/model/property-form.hpp"
#include "../src/model/web-files.hpp"
#include "../src/model/display-fit.hpp"
#include "../src/model/stream-platforms.hpp"
#include "../src/model/captures.hpp"
#include "../src/controller/capture-controller.hpp"
#include "../src/obs/capture-port.hpp"
#include "../src/model/live-scenes.hpp"
#include "../src/controller/live-scenes-controller.hpp"
#include "../src/obs/scene-port.hpp"
#include "../src/model/transitions.hpp"
#include "../src/controller/transitions-controller.hpp"
#include "../src/obs/transition-port.hpp"
#include "../src/model/filters.hpp"
#include "../src/controller/filters-controller.hpp"
#include "../src/obs/filter-port.hpp"
#include "../src/model/output-stats.hpp"
#include "../src/controller/stats-controller.hpp"
#include "../src/obs/stats-port.hpp"
#include "../src/model/reaction-profile.hpp"
#include "../src/state/reaction-state.hpp"
#include "../src/controller/reaction-controller.hpp"
#include "../src/model/multiview.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QThread>
#include <cstdio>
#include <thread>
#include <vector>

using namespace fiji;

static int failures = 0;

static void check(bool ok, const char *what, int line)
{
	if (!ok) {
		std::printf("FAIL line %d: %s\n", line, what);
		failures++;
	}
}
#define CHECK(x) check((x), #x, __LINE__)

static void settle()
{
	for (int i = 0; i < 20; i++) {
		QCoreApplication::processEvents();
	}
}

// ---- a fake OBS ----------------------------------------------------------------------------------------
class FakeObs final : public obs::ObsApi, public obs::OutputBackend {
public:
	QStringList calls;
	obs::ObsCall next;

	model::ObsSnapshot snapshot() override
	{
		model::ObsSnapshot s;
		s.canvases = {model::CanvasState{"Main", true, "Gameplay", "", false, {"Gameplay", "BRB"}, {"Fade"}},
			      model::CanvasState{"Vertical", false, "Camera", "Full", true, {"Camera", "Full"}, {}}};
		s.outputs = {model::OutputStatus{"Stream", "stream", "", "", true, true, false, 90, 3, 1000},
			     model::OutputStatus{"TikTok", "rtmp", "Vertical", "Phones", false, false, false, 0, 0, 0}};
		s.decks = {model::DeckSummary{"d1", "Stream", 15}};
		s.running = {"b7"};
		s.on = {"t1"};
		return s;
	}
	obs::ObsCall record(const QString &call)
	{
		calls.append(call);
		auto result = next;
		next = obs::ObsCall();
		return result;
	}
	obs::ObsCall switchScene(const QString &scene, const QString &canvas) override { return record("switch " + scene + "@" + canvas); }
	obs::ObsCall setTransition(const QString &c, const QString &t) override { return record("transition " + c + " " + t); }
	obs::ObsCall runTransition(const QString &c) override { return record("run " + c); }
	QList<model::OutputStatus> outputs() override { return snapshot().outputs; }
	obs::ObsCall startAll() override { return record("start all"); }
	obs::ObsCall stopAll() override { return record("stop all"); }
	obs::ObsCall startGroup(const QString &g) override { return record("start group " + g); }
	obs::ObsCall stopGroup(const QString &g) override { return record("stop group " + g); }
	obs::ObsCall startMain(const QString &k) override { return record("start main " + k); }
	obs::ObsCall stopMain(const QString &k) override { return record("stop main " + k); }
	obs::ObsCall startOutput(const QString &n) override { return record("start " + n); }
	obs::ObsCall stopOutput(const QString &n) override { return record("stop " + n); }
	obs::ObsCall webFile(const QString &n) override { return record("file " + n); }
	obs::ObsCall look() override { return record("look"); }
};

// ---- the link state machine ----------------------------------------------------------------------------
static void test_link_states()
{
	using state::LinkReason;
	using state::LinkStateId;
	state::LinkStateMachine m;
	QList<LinkStateId> seen;
	QList<bool> twitch;
	QObject::connect(&m, &state::LinkStateMachine::stateChanged, [&](LinkStateId s) { seen.append(s); });
	QObject::connect(&m, &state::LinkStateMachine::twitchFeaturesAvailableChanged, [&](bool on) { twitch.append(on); });

	CHECK(m.state() == LinkStateId::STANDALONE && m.lastReason() == LinkReason::NoAddress);
	CHECK(!m.twitchFeaturesAvailable());
	m.dropped();           // ignored: not a transition from STANDALONE
	m.helloCompleted({"scenes"});
	CHECK(m.state() == LinkStateId::STANDALONE && seen.isEmpty());

	m.addressSet("wss://bot/x");
	CHECK(m.state() == LinkStateId::CONNECTING && m.lastReason() == LinkReason::None);
	m.failed(LinkReason::Refused, "connection refused"); // passing: keeps CONNECTING
	CHECK(m.state() == LinkStateId::CONNECTING && m.lastDetail() == "connection refused");
	m.helloCompleted({"scenes", "chat"});
	CHECK(m.state() == LinkStateId::LINKED && m.twitchFeaturesAvailable() && m.accepts("chat"));
	m.dropped();
	CHECK(m.state() == LinkStateId::CONNECTING && m.lastReason() == LinkReason::Dropped);
	CHECK(m.acceptedCapabilities().isEmpty() && !m.twitchFeaturesAvailable());
	m.helloCompleted({"scenes"});
	m.failed(LinkReason::VersionMismatch, "2.0"); // final: STANDALONE with the reason
	CHECK(m.state() == LinkStateId::STANDALONE && m.lastReason() == LinkReason::VersionMismatch);
	m.addressSet("wss://bot/x");
	m.failed(LinkReason::BadAddress, "no scheme");
	CHECK(m.state() == LinkStateId::STANDALONE && m.lastReason() == LinkReason::BadAddress);
	m.addressSet("wss://bot/x");
	m.helloCompleted({});
	m.addressCleared();
	CHECK(m.state() == LinkStateId::STANDALONE && m.lastReason() == LinkReason::AddressCleared);
	CHECK((seen == QList<LinkStateId>{LinkStateId::CONNECTING, LinkStateId::LINKED, LinkStateId::CONNECTING,
					  LinkStateId::LINKED, LinkStateId::STANDALONE, LinkStateId::CONNECTING,
					  LinkStateId::STANDALONE, LinkStateId::CONNECTING, LinkStateId::LINKED,
					  LinkStateId::STANDALONE}));
	CHECK((twitch == QList<bool>{true, false, true, false, true, false}));
}

// ---- the dispatcher ------------------------------------------------------------------------------------
class Recorder final : public controller::CommandHandler {
public:
	QStringList ran;
	QList<Qt::HANDLE> threads;
	QStringList actions() const override { return {"a.one", "a.two"}; }
	controller::CommandResult handle(const controller::Command &c) override
	{
		ran.append(c.action + ":" + c.payload.value("n").toString());
		threads.append(QThread::currentThreadId());
		return {};
	}
};

static void test_dispatcher()
{
	controller::CommandDispatcher d;
	Recorder r;
	d.registerHandler(&r);
	QList<controller::CommandResult> replies;
	std::thread other([&d, &replies] {
		for (int i = 0; i < 3; i++) {
			d.post({"a.one", {{"n", QString::number(i)}}, controller::CommandSource::Bridge, {}},
			       [&replies](const controller::CommandResult &res) { replies.append(res); });
		}
	});
	other.join();
	d.post({"a.nope", {}, controller::CommandSource::Ui, {}},
	       [&replies](const controller::CommandResult &res) { replies.append(res); });
	CHECK(d.pending() == 4);
	CHECK(r.ran.isEmpty()); // nothing runs on the posting thread
	settle();
	CHECK((r.ran == QStringList{"a.one:0", "a.one:1", "a.one:2"}));
	for (auto t : r.threads) {
		CHECK(t == QThread::currentThreadId()); // all on the consumer (this) thread
	}
	CHECK(replies.size() == 4 && replies[3].code == "UNKNOWN_ACTION" && !replies[3].ok);
	CHECK(d.pending() == 0);
}

// ---- the envelope --------------------------------------------------------------------------------------
static void test_envelope()
{
	bridge::Envelope e;
	e.type = bridge::MessageType::COMMAND;
	e.id = "c-1";
	e.action = "scene.switch";
	e.payload = {{"scene", "BRB"}};
	const auto back = bridge::Envelope::parse(e.serialise());
	CHECK(back && back->type == e.type && back->id == "c-1" && back->payload == e.payload && back->version == "1.4");
	bridge::Envelope event;
	event.action = "deck.changed";
	CHECK(QJsonDocument::fromJson(event.serialise()).object().value("id").isNull());
	for (const char *bad : {"not json", "[]", R"({"type":"EVENT","action":"x"})",
				R"({"version":"1.2","type":"NOPE","action":"x"})", R"({"version":"1.2","type":"EVENT"})",
				R"({"version":"1.2","type":"EVENT","action":"x","payload":[]})"}) {
		CHECK(!bridge::Envelope::parse(bad));
	}
	CHECK(bridge::catalogue().version == bridge::kContractVersion);
	CHECK(bridge::catalogue().actions.value("scene.switch").defines("canvas"));
}

// ---- the ACL -------------------------------------------------------------------------------------------
struct Wire {
	std::vector<QJsonObject> sent;
	QJsonObject last(const QString &type, const QString &action = QString()) const
	{
		for (auto it = sent.rbegin(); it != sent.rend(); ++it) {
			if (it->value("type").toString() == type && (action.isEmpty() || it->value("action").toString() == action)) {
				return *it;
			}
		}
		return {};
	}
	int count(const QString &type, const QString &action) const
	{
		int n = 0;
		for (const auto &m : sent) {
			n += m.value("type").toString() == type && m.value("action").toString() == action;
		}
		return n;
	}
};

static QByteArray frame(const QString &type, const QString &action, const QJsonObject &payload, const QString &id = {},
			const QString &version = "1.3")
{
	return QJsonDocument(QJsonObject{{"version", version}, {"id", id}, {"type", type}, {"action", action}, {"payload", payload}})
		.toJson(QJsonDocument::Compact);
}

// Stands in for the deck controller in the bridge test.
class PressRecorder final : public controller::CommandHandler {
public:
	QStringList pressed;
	QStringList actions() const override { return {"deck.press"}; }
	controller::CommandResult handle(const controller::Command &c) override
	{
		pressed.append(c.payload.value("button").toString() + " " + c.payload.value("vars").toObject().value("user").toString());
		return {};
	}
};

static void test_acl()
{
	controller::CommandDispatcher dispatcher;
	FakeObs obs;
	controller::ObsCommandHandler handler(obs);
	dispatcher.registerHandler(&handler);
	PressRecorder presses;
	dispatcher.registerHandler(&presses);
	state::OutputStates outputStates;
	controller::OutputController outputs(obs, outputStates);
	dispatcher.registerHandler(&outputs);
	state::LinkStateMachine link;
	bridge::BridgeAcl acl(dispatcher, link, "0.6.0");
	Wire wire;
	bool refused = false;
	acl.send = [&wire](const QByteArray &f) { wire.sent.push_back(QJsonDocument::fromJson(f).object()); };
	acl.refuse = [&refused] { refused = true; };

	link.addressSet("wss://bot/x");
	acl.onOpen();
	const auto hello = wire.last("HELLO");
	CHECK(hello.value("payload").toObject().value("capabilities").toArray().size() == 8);
	CHECK(hello.value("payload").toObject().value("app_version").toString() == "0.6.0");
	CHECK(hello.value("version").toString() == "1.4");

	acl.onFrame(frame("COMMAND", "scene.switch", {{"scene", "BRB"}}, "early")); // before the handshake: dropped
	settle();
	CHECK(wire.sent.size() == 1 && obs.calls.isEmpty());

	acl.onFrame(frame("HELLO", "link.hello",
			  {{"role", "bot"}, {"app", "fiji-chan"}, {"app_version", "1.4.0"},
			   {"capabilities", QJsonArray{"scenes", "outputs", "output.alerts", "decks", "chat"}},
			   {"accepted", QJsonArray{"scenes", "outputs", "output.alerts", "decks", "chat", "warp"}}},
			  hello.value("id").toString(), "1.0"));
	settle();
	CHECK(acl.linked() && link.state() == state::LinkStateId::LINKED);
	CHECK((link.acceptedCapabilities() == QStringList{"scenes", "outputs", "output.alerts", "decks", "chat"}));
	const auto snapshot = wire.last("SYNC_STATE").value("payload").toObject();
	const auto main = snapshot.value("canvases").toArray().at(0).toObject();
	CHECK(main.value("canvas").toString() == "Main" && main.value("main").toBool() && main.value("preview").isNull());
	const auto stream = snapshot.value("outputs").toArray().at(0).toObject();
	CHECK(stream.value("state").toString() == "ACTIVE" && stream.value("uptime").toInt() == 90 && stream.value("main").toBool());
	CHECK(snapshot.value("decks").toArray().size() == 1 && snapshot.value("running").toArray().at(0).toString() == "b7");
	CHECK(snapshot.value("on").toArray().at(0).toString() == "t1"); // contract 1.4: toggle keys that are on

	// commands -> the handler -> ACKs
	acl.onFrame(frame("COMMAND", "scene.switch", {{"scene", "BRB"}, {"fade", true}}, "c-1"));
	acl.onFrame(frame("COMMAND", "scene.switch", {{"scene", "Full"}, {"canvas", "Vertical"}}, "c-2"));
	settle();
	CHECK((obs.calls == QStringList{"switch BRB@", "switch Full@Vertical"}));
	auto ack = wire.last("ACK", "scene.switch");
	CHECK(ack.value("id").toString() == "c-2" && ack.value("payload").toObject().value("ok").toBool());

	acl.onFrame(frame("COMMAND", "output.start", {{"target", "all"}}, "c-3"));
	settle();
	const auto started = wire.last("ACK", "output.start").value("payload").toObject().value("result").toObject();
	CHECK(started.value("started").toArray().size() == 2 && obs.calls.contains("start all"));
	CHECK(outputStates.state("TikTok") == state::OutputStateId::STARTING);
	CHECK(outputStates.state("Stream") == state::OutputStateId::IDLE); // already live (the fake says so) is untouched by asking

	acl.onFrame(frame("COMMAND", "output.stop", {{"target", "Nope"}}, "c-4"));
	acl.onFrame(frame("COMMAND", "output.stop", {}, "c-5"));                       // target missing
	acl.onFrame(frame("COMMAND", "transition.run", {{"canvas", "Vertical"}}, "c-6")); // transitions not accepted
	acl.onFrame(frame("COMMAND", "scene.teleport", {}, "c-7"));
	acl.onFrame(frame("COMMAND", "output.state", {}, "c-8")); // an EVENT, not a COMMAND
	settle();
	const auto error = [&wire](const QString &id) {
		for (const auto &m : wire.sent) {
			if (m.value("type").toString() == "ACK" && m.value("id").toString() == id) {
				return m.value("payload").toObject().value("error").toObject().value("code").toString();
			}
		}
		return QString("no ACK");
	};
	CHECK(error("c-4") == "NOT_FOUND");
	CHECK(error("c-5") == "BAD_REQUEST");
	CHECK(error("c-6") == "UNKNOWN_ACTION" && !obs.calls.contains("run Vertical"));
	CHECK(error("c-7") == "UNKNOWN_ACTION" && error("c-8") == "UNKNOWN_ACTION");

	acl.onFrame(frame("COMMAND", "deck.press", {{"button", "b1"}, {"vars", QJsonObject{{"user", "Ana"}}}}, "c-9"));
	settle();
	CHECK((presses.pressed == QStringList{"b1 Ana"}));

	// state.sync: the ACK, then a SYNC_STATE with the command's id
	const int snapshots = wire.count("SYNC_STATE", "state.snapshot");
	acl.onFrame(frame("COMMAND", "state.sync", {}, "sync-1"));
	settle();
	CHECK(wire.count("SYNC_STATE", "state.snapshot") == snapshots + 1);
	CHECK(wire.last("SYNC_STATE").value("id").toString() == "sync-1");
	CHECK(wire.last("ACK", "state.sync").value("id").toString() == "sync-1");

	// the plugin's own events -> contract EVENTs
	acl.publishOutputState("Stream", "FAILED", "Disconnected");
	auto state = wire.last("EVENT", "output.state").value("payload").toObject();
	CHECK(state.value("state").toString() == "FAILED" && state.value("kind").toString() == "stream");
	CHECK(state.value("error").toString() == "Disconnected");
	acl.publishOutputState("TikTok", "STARTING");
	CHECK(wire.last("EVENT", "output.state").value("payload").toObject().value("state").toString() == "STARTING");
	CHECK(!wire.last("EVENT", "output.state").value("payload").toObject().contains("error"));
	acl.onPluginEvent("switch_scene", {{"canvas", "Vertical"}, {"new_scene", "Full"}, {"old_scene", "Camera"}, {"width", 1080}});
	const auto program = wire.last("EVENT", "scene.program").value("payload").toObject();
	CHECK(program.value("scene").toString() == "Full" && program.value("previous").toString() == "Camera" && !program.contains("width"));
	acl.onPluginEvent("say", {{"text", QString(600, QChar('x'))}});
	CHECK(wire.last("EVENT", "chat.say").value("payload").toObject().value("text").toString().size() == 480);
	acl.onPluginEvent("button_state", {{"button", "b1"}, {"running", true}});
	CHECK(wire.last("EVENT", "deck.key").value("payload").toObject().value("running").toBool());
	CHECK(!wire.last("EVENT", "deck.key").value("payload").toObject().contains("on")); // not a toggle key
	acl.onPluginEvent("button_state", {{"button", "t1"}, {"running", false}, {"on", true}});
	CHECK(wire.last("EVENT", "deck.key").value("payload").toObject().value("on").toBool());
	CHECK(wire.last("EVENT", "deck.key").value("id").isNull());
	const int before = wire.count("SYNC_STATE", "state.snapshot");
	acl.onPluginEvent("outputs_changed", {});
	settle();
	CHECK(wire.count("SYNC_STATE", "state.snapshot") == before + 1); // no event covers it: a fresh snapshot
	acl.onPluginEvent("studio_mode_changed", {{"enabled", true}});     // not in the contract: nothing sent
	CHECK(wire.last("EVENT", "studio_mode_changed").isEmpty());

	acl.reportDroppedFrames();
	settle();
	CHECK(wire.count("EVENT", "output.dropped") == 1); // only the active output
	CHECK(wire.last("EVENT", "output.dropped").value("payload").toObject().value("dropped_frames").toInt() == 3);

	// the connection drops: CONNECTING, and nothing more is sent
	acl.onClosed();
	settle();
	CHECK(!acl.linked() && link.state() == state::LinkStateId::CONNECTING);
	const auto sentBefore = wire.sent.size();
	acl.onPluginEvent("say", {{"text", "hi"}});
	CHECK(wire.sent.size() == sentBefore);

	// a bot speaking another major version turns the plugin away: STANDALONE, and no more retries
	acl.onOpen();
	acl.onFrame(frame("HELLO", "link.hello", {{"accepted", QJsonArray{}}, {"reject", "version"}}, "h", "2.0"));
	settle();
	CHECK(refused && !acl.linked() && link.state() == state::LinkStateId::STANDALONE);
	CHECK(link.lastReason() == state::LinkReason::VersionMismatch);
}

// A bot older than 1.4.0 never sends a HELLO back (contract section 3.4): the plugin gives up instead of
// waiting in CONNECTING forever.
static void test_acl_hello_timeout()
{
	controller::CommandDispatcher dispatcher;
	state::LinkStateMachine link;
	bridge::BridgeAcl acl(dispatcher, link, "0.9.0");
	bool refused = false;
	acl.send = [](const QByteArray &) {};
	acl.refuse = [&refused] { refused = true; };
	acl.setHelloTimeout(50);

	// the bot answers in time: linked, and the timer does nothing afterwards
	link.addressSet("wss://bot/x");
	acl.onOpen();
	acl.onFrame(frame("HELLO", "link.hello", {{"accepted", QJsonArray{"scenes"}}}, "h", "1.3"));
	settle();
	QElapsedTimer waited;
	waited.start();
	while (waited.elapsed() < 120) {
		settle();
	}
	CHECK(!refused && link.state() == state::LinkStateId::LINKED);

	// a contract-0 bot: only its own frames, never a HELLO
	acl.onClosed();
	settle();
	acl.onOpen();
	acl.onFrame(QByteArray(R"({"type":"request","id":"1","request":"get_status"})"));
	waited.restart();
	while (waited.elapsed() < 120) {
		settle();
	}
	CHECK(refused && !acl.linked() && link.state() == state::LinkStateId::STANDALONE);
	CHECK(link.lastReason() == state::LinkReason::VersionMismatch);
}

static void test_handler_rejects_bad_payloads()
{
	FakeObs obs;
	controller::ObsCommandHandler handler(obs);
	CHECK(handler.handle({"scene.switch", {}, controller::CommandSource::Ui, {}}).code == "BAD_REQUEST");
	CHECK(handler.handle({"deck.save", {{"deck", "x"}}, controller::CommandSource::Ui, {}}).code == "UNKNOWN_ACTION"); // the decks' own
	const auto snapshot = handler.handle({"state.snapshot", {}, controller::CommandSource::Ui, {}});
	CHECK(snapshot.ok && model::ObsSnapshot::fromJson(snapshot.result).outputs.size() == 2);
	CHECK(model::ObsSnapshot::fromJson(snapshot.result).canvases.at(1).studioMode);
	CHECK(obs.calls.isEmpty());
}


// ---- the decks -----------------------------------------------------------------------------------------
class MemoryStore final : public model::LocalStore {
public:
	QHash<QString, QJsonObject> saved;
	int saves = 0;
	QJsonObject load(const QString &key) const override { return saved.value(key); }
	bool save(const QString &key, const QJsonObject &value) override
	{
		saved.insert(key, value);
		saves++;
		return true;
	}
};

class FakeSteps final : public obs::DeckSteps {
public:
	QStringList ran;
	QStringList stopped;
	bool monitoring = false;
	void run(const QJsonObject &step) override { ran.append(step.value("type").toString() + ":" + step.value("scene").toString()); }
	void stopSounds(const QString &name) override { stopped.append(name.isEmpty() ? "*" : name); }
	void setSoundMonitoring(bool on) override { monitoring = on; }
};

class FakeHotkeys final : public obs::DeckHotkeys {
public:
	QStringList registered;
	QHash<QString, QJsonArray> bound;
	int unregistered = 0;
	void registerAll(const QJsonArray &decks) override
	{
		registered.clear();
		for (const auto &d : decks) {
			for (const auto &b : d.toObject().value("buttons").toArray()) {
				registered.append(b.toObject().value("id").toString());
			}
		}
	}
	void unregisterAll() override
	{
		registered.clear();
		unregistered++;
	}
	QHash<QString, QJsonArray> bindings() const override { return bound; }
};

static QJsonObject button(const char *id, QJsonArray steps, QJsonArray triggers = {})
{
	return {{"id", id}, {"text", id}, {"steps", steps}, {"triggers", triggers}};
}

static QJsonObject toggleButton(const char *id, QJsonArray on, QJsonArray off)
{
	auto b = button(id, on);
	b.insert("toggle", true);
	b.insert("release", off);
	return b;
}

static void test_deck_model()
{
	MemoryStore store;
	store.saved.insert("decks", QJsonObject{{"version", 1}, {"sound_monitoring", false},
					       {"decks", QJsonArray{QJsonObject{{"id", "d1"}, {"buttons", QJsonArray{button("b1", {})}}}}}});
	model::DeckModel m(store);
	m.load();
	CHECK(m.decks().size() == 1 && !m.soundMonitoring() && m.hasButton("b1") && !m.hasButton("b9"));
	int changes = 0;
	QObject::connect(&m, &model::DeckModel::decksChanged, [&] { changes++; });

	// a new deck gets an id, and a button id already used by another deck is replaced
	const auto saved = m.saveDeck(QJsonObject{{"name", "Two"},
						  {"buttons", QJsonArray{button("b1", {}), button("", {}), button("b3", {}, QJsonArray{QJsonObject{{"type", "sub"}}})}}});
	const auto ids = saved.value("buttons").toArray();
	CHECK(!saved.value("id").toString().isEmpty() && changes == 1 && store.saves == 1);
	CHECK(ids.at(0).toObject().value("id").toString() != "b1" && !ids.at(1).toObject().value("id").toString().isEmpty());
	CHECK(ids.at(2).toObject().value("id").toString() == "b3");
	CHECK(store.saved.value("decks").value("decks").toArray().size() == 2 && store.saved.value("decks").value("version").toInt() == 1);
	const auto triggers = m.triggers();
	CHECK(triggers.size() == 1 && triggers.at(0).toObject().value("button").toString() == "b3");
	CHECK(triggers.at(0).toObject().value("deck").toString() == saved.value("id").toString());

	// saving the same deck again replaces it, keeping its own button ids
	auto again = saved;
	again.insert("name", "Renamed");
	CHECK(m.saveDeck(again).value("buttons") == saved.value("buttons") && m.decks().size() == 2);

	CHECK(m.deleteDeck("d1", {{"b3", QJsonArray{QJsonObject{{"key", "OBS_KEY_F5"}}}}}) && !m.deleteDeck("d1"));
	CHECK(m.decks().size() == 1 && changes == 3);
	CHECK(store.saved.value("decks").value("decks").toArray().at(0).toObject().value("buttons").toArray().at(2).toObject().value("hotkey").toArray().size() == 1);
}

static void test_key_states()
{
	using state::KeyInput;
	using state::KeyState;
	CHECK(state::next(KeyState::IDLE, KeyInput::Pressed) == KeyState::HELD);
	CHECK(state::next(KeyState::HELD, KeyInput::RunStarted) == KeyState::HELD_RUNNING);
	CHECK(state::next(KeyState::HELD_RUNNING, KeyInput::Released) == KeyState::RUNNING);
	CHECK(state::next(KeyState::RUNNING, KeyInput::RunEnded) == KeyState::IDLE);
	CHECK(state::next(KeyState::HELD_RUNNING, KeyInput::RunEnded) == KeyState::HELD);
	CHECK(state::next(KeyState::IDLE, KeyInput::Released) == KeyState::IDLE); // not a transition: nothing changes
	state::DeckKeys keys;
	QStringList seen;
	QObject::connect(&keys, &state::DeckKeys::keyStateChanged,
			 [&](const QString &b, KeyState s) { seen.append(b + "=" + state::keyStateName(s)); });
	keys.input("b1", KeyInput::Pressed);
	keys.input("b1", KeyInput::Pressed);
	keys.input("b1", KeyInput::Released);
	keys.input("b2", KeyInput::RunStarted);
	keys.clear();
	CHECK((seen == QStringList{"b1=held", "b1=idle", "b2=running", "b2=idle"}));
	CHECK(keys.state("b2") == KeyState::IDLE);
}

static void test_deck_toggles()
{
	state::DeckToggles toggles;
	QStringList seen;
	QObject::connect(&toggles, &state::DeckToggles::toggled,
			 [&](const QString &b, bool on) { seen.append(b + (on ? "+" : "-")); });
	toggles.set("t2", true);
	toggles.set("t1", true);
	toggles.set("t1", true); // already on: nothing changes
	CHECK(toggles.isOn("t1") && (toggles.on() == QStringList{"t1", "t2"}));
	toggles.forget("t1");
	toggles.forget("nope");
	toggles.clear();
	CHECK((seen == QStringList{"t2+", "t1+", "t1-", "t2-"}) && toggles.on().isEmpty());
}

static void test_deck_controller()
{
	MemoryStore store;
	store.saved.insert("decks", QJsonObject{{"decks", QJsonArray{QJsonObject{
		{"id", "d1"}, {"name", "Stream"},
		{"buttons", QJsonArray{
			button("brb", QJsonArray{QJsonObject{{"type", "scene"}, {"scene", "BRB"}, {"at", 0}},
						 QJsonObject{{"type", "chat"}, {"text", "brb, /$user$/!"}, {"at", 0}},
						 QJsonObject{{"type", "notify"}, {"text", "on a break"}, {"at", 100}}}),
			button("long", QJsonArray{QJsonObject{{"type", "wait"}, {"ms", 1000}}, QJsonObject{{"type", "scene"}, {"scene", "Live"}}}),
			toggleButton("mic", QJsonArray{QJsonObject{{"type", "scene"}, {"scene", "Muted"}}},
				     QJsonArray{QJsonObject{{"type", "scene"}, {"scene", "Talking"}}})}}}}}});
	model::DeckModel model(store);
	state::DeckKeys keys;
	state::DeckToggles toggles;
	FakeSteps steps;
	FakeHotkeys hotkeys;
	controller::DeckController decks(model, keys, toggles, steps, hotkeys);
	qint64 clock = 0;
	decks.setClock([&clock] { return clock; });
	QStringList said, notes, changes;
	QObject::connect(&decks, &controller::DeckController::say, [&](const QString &t) { said.append(t); });
	QObject::connect(&decks, &controller::DeckController::notice, [&](const QString &t) { notes.append(t); });
	QObject::connect(&decks, &controller::DeckController::keyChanged,
			 [&](const QString &b, bool r) { changes.append(b + (r ? "+" : "-")); });
	decks.start();
	CHECK(steps.monitoring && (hotkeys.registered == QStringList{"brb", "long", "mic"}));

	const auto cmd = [](const char *action, QJsonObject payload, controller::CommandSource source = controller::CommandSource::Bridge) {
		return controller::Command{QString::fromLatin1(action), payload, source, {}};
	};
	CHECK(decks.handle(cmd("deck.press", {{"button", "brb"}, {"vars", QJsonObject{{"user", "Ana"}}}})).ok);
	CHECK((steps.ran == QStringList{"scene:BRB"}) && (said == QStringList{"brb, Ana!"}) && notes.isEmpty());
	clock = 150;
	decks.tick();
	CHECK((notes == QStringList{"on a break"}) && (changes == QStringList{"brb+", "brb-"}));
	CHECK(decks.handle(cmd("deck.press", {{"button", "nope"}})).code == "NOT_FOUND");

	// a hotkey holds the key down; the state shows it
	CHECK(decks.handle(cmd("deck.press", {{"button", "long"}}, controller::CommandSource::Hotkey)).ok);
	CHECK(keys.state("long") == state::KeyState::HELD_RUNNING);
	CHECK(decks.handle(cmd("deck.press", {{"button", "long"}})).code == "BUSY");
	auto stateNow = decks.handle(cmd("deck.state", {})).result;
	CHECK(stateNow.value("running").toArray().at(0).toString() == "long" && stateNow.value("keys").toObject().value("long").toString() == "held_running");
	decks.handle(cmd("deck.release", {{"button", "long"}}, controller::CommandSource::Hotkey));
	CHECK(keys.state("long") == state::KeyState::RUNNING);
	CHECK(decks.handle(cmd("deck.stop", {})).code == "BAD_REQUEST");
	CHECK(decks.handle(cmd("deck.stop", {{"button", "all"}})).ok && (steps.stopped == QStringList{"*"}));
	CHECK(keys.state("long") == state::KeyState::IDLE);

	// a toggle key: the first press runs its steps and switches it on, letting go does nothing, the next press runs
	// its release list and switches it off
	QStringList flips;
	QObject::connect(&decks, &controller::DeckController::toggleChanged,
			 [&](const QString &b, bool on) { flips.append(b + (on ? "+" : "-")); });
	steps.ran.clear();
	CHECK(decks.isToggle("mic") && !decks.isToggle("brb") && !decks.isOn("mic"));
	CHECK(decks.handle(cmd("deck.press", {{"button", "mic"}})).ok && decks.isOn("mic"));
	CHECK(decks.handle(cmd("deck.release", {{"button", "mic"}})).ok && decks.isOn("mic"));
	CHECK(decks.handle(cmd("deck.state", {})).result.value("on").toArray().at(0).toString() == "mic");
	CHECK(decks.handle(cmd("deck.fire", {{"button", "mic"}})).ok && !decks.isOn("mic")); // a trigger flips it too
	CHECK((steps.ran == QStringList{"scene:Muted", "scene:Talking"}) && (flips == QStringList{"mic+", "mic-"}));
	CHECK(decks.handle(cmd("deck.state", {})).result.value("on").toArray().isEmpty());
	CHECK(decks.handle(cmd("deck.press", {{"button", "mic"}})).ok && decks.isOn("mic"));

	// editing keeps what was bound in OBS and registers the hotkeys again
	hotkeys.bound.insert("brb", QJsonArray{QJsonObject{{"key", "OBS_KEY_F1"}}});
	auto deck = model.decks().at(0).toObject();
	deck.insert("name", "Renamed");
	const auto saved = decks.handle(cmd("deck.save", {{"deck", deck}}));
	CHECK(saved.ok && saved.result.value("deck").toObject().value("name").toString() == "Renamed");
	CHECK(hotkeys.unregistered >= 1 && (hotkeys.registered == QStringList{"brb", "long", "mic"}));
	CHECK(store.saved.value("decks").value("decks").toArray().at(0).toObject().value("buttons").toArray().at(0).toObject().value("hotkey").toArray().size() == 1);
	CHECK(decks.handle(cmd("deck.save", {})).code == "BAD_REQUEST" && (hotkeys.registered == QStringList{"brb", "long", "mic"}));
	CHECK(decks.isOn("mic")); // still a toggle after the rename: it stays on
	CHECK(decks.handle(cmd("deck.delete", {{"id", "zz"}})).code == "NOT_FOUND");
	CHECK(decks.handle(cmd("deck.delete", {{"id", "d1"}})).ok && hotkeys.registered.isEmpty());
	CHECK(!decks.isOn("mic") && (flips.last() == "mic-")); // its deck is gone: forgotten
	CHECK(decks.handle(cmd("deck.list", {})).result.value("decks").toArray().isEmpty());

	// the dispatcher's call runs it right away on its own thread
	controller::CommandDispatcher dispatcher;
	dispatcher.registerHandler(&decks);
	CHECK(dispatcher.call(cmd("deck.list", {})).ok && dispatcher.call(cmd("deck.nope", {})).code == "UNKNOWN_ACTION");
	decks.shutdown();
	CHECK(hotkeys.registered.isEmpty());
}

// ---- outputs ---------------------------------------------------------------------------------------
static void test_output_targets()
{
	using Kind = model::OutputPlan::Kind;
	QList<model::OutputStatus> list{{"Stream", "stream", "", "", true, true, false, 0, 0, 0},
					{"TikTok", "rtmp", "Vertical", "Phones", false, false, false, 0, 0, 0},
					{"Shorts", "rtmp", "Vertical", "Phones", false, false, false, 0, 0, 0},
					{"Backup", "rtmp", "", "", false, false, false, 0, 0, 0}};
	auto all = model::planOutputs("all", list);
	CHECK(all.kind == Kind::All && all.names.size() == 4);
	auto group = model::planOutputs("Phones", list);
	CHECK(group.kind == Kind::Group && (group.names == QStringList{"TikTok", "Shorts"}));
	auto byKind = model::planOutputs("stream", list);
	CHECK(byKind.kind == Kind::Main && byKind.mainKind == "stream" && (byKind.names == QStringList{"Stream"}));
	auto byName = model::planOutputs("Stream", list);
	CHECK(byName.kind == Kind::Main && byName.mainKind == "stream");
	auto record = model::planOutputs("record", list);
	CHECK(record.kind == Kind::Main && (record.names == QStringList{"record"}));
	CHECK(model::planOutputs("Backup", list).kind == Kind::Named);
	CHECK(model::planOutputs("Nope", list).kind == Kind::None);
}

static void test_output_states()
{
	using I = state::OutputInput;
	using S = state::OutputStateId;
	CHECK(state::nextOutputState(S::IDLE, I::StartAsked) == S::STARTING);
	CHECK(state::nextOutputState(S::STARTING, I::Started) == S::ACTIVE);
	CHECK(state::nextOutputState(S::ACTIVE, I::Reconnecting) == S::RECONNECTING);
	CHECK(state::nextOutputState(S::RECONNECTING, I::Reconnected) == S::ACTIVE);
	CHECK(state::nextOutputState(S::ACTIVE, I::StopAsked) == S::STOPPING);
	CHECK(state::nextOutputState(S::STOPPING, I::Stopped) == S::IDLE);
	CHECK(state::nextOutputState(S::ACTIVE, I::Failed) == S::FAILED);
	CHECK(state::nextOutputState(S::FAILED, I::StartAsked) == S::STARTING);
	CHECK(state::nextOutputState(S::STOPPING, I::StartAsked) == S::STOPPING); // not a transition
	state::OutputStates states;
	QStringList seen;
	QObject::connect(&states, &state::OutputStates::stateChanged, [&](const QString &o, S s, const QString &e) {
		seen.append(o + "=" + state::outputStateName(s) + (e.isEmpty() ? "" : "(" + e + ")"));
	});
	states.input("Twitch", I::StartAsked);
	states.onPluginEvent("start_output", "Twitch", "");
	states.onPluginEvent("output_reconnecting", "Twitch", "");
	states.onPluginEvent("output_reconnected", "Twitch", "");
	states.onPluginEvent("stop_output", "Twitch", "Disconnected");
	states.onPluginEvent("start_output", "Local", ""); // started outside the plugin
	states.onPluginEvent("stop_output", "Local", "");
	states.onPluginEvent("canvas_changed", "Twitch", "");
	CHECK((seen == QStringList{"Twitch=STARTING", "Twitch=ACTIVE", "Twitch=RECONNECTING", "Twitch=ACTIVE",
				   "Twitch=FAILED(Disconnected)", "Local=ACTIVE", "Local=IDLE"}));
	CHECK(states.lastError("Twitch") == "Disconnected" && states.state("Local") == S::IDLE);
}

static void test_output_controller()
{
	FakeObs obs;
	state::OutputStates states;
	controller::OutputController outputs(obs, states);
	const auto run = [&](const char *action, const char *target) {
		return outputs.handle({action, target ? QJsonObject{{"target", target}} : QJsonObject{}, controller::CommandSource::Ui, {}});
	};
	CHECK(run("output.start", "stream").ok && obs.calls.last() == "start main stream");
	CHECK(run("output.stop", "TikTok").result.value("stopped").toArray().at(0).toString() == "TikTok");
	CHECK(obs.calls.last() == "stop TikTok" && states.state("TikTok") == state::OutputStateId::IDLE); // idle stays idle
	CHECK(run("output.start", "Phones").ok && obs.calls.last() == "start group Phones");
	CHECK(states.state("TikTok") == state::OutputStateId::STARTING);
	CHECK(run("output.start", "Nope").code == "NOT_FOUND" && run("output.start", nullptr).code == "BAD_REQUEST");
	obs.next = obs::ObsCall::failed("OBS_ERROR", "no encoder");
	const auto refused = run("output.stop", "all");
	CHECK(!refused.ok && refused.message == "no encoder" && states.state("TikTok") == state::OutputStateId::STARTING);
}

// ---- the look ------------------------------------------------------------------------------------------
static void test_themes()
{
	const QMap<QString, QByteArray> shipped{{"Fiji_Sun.obt", "sun 2"}, {"Fiji_Moon.obt", "moon"}, {"FijiSun/check.svg", "icon"},
						{"README.txt", "not a theme"}};
	const QMap<QString, QByteArray> fresh = {};
	auto first = model::planThemes(shipped, fresh);
	CHECK(first.write.size() == 3 && first.added == 2 && first.remove.isEmpty()); // icons do not count as themes
	CHECK(first.newThemes.size() == 2 && !first.newThemes.contains("FijiSun/check.svg"));
	const QMap<QString, QByteArray> installed{{"Fiji_Sun.obt", "sun 1"}, {"Fiji_Moon.obt", "moon"}, {"FijiSun/check.svg", "icon"},
						  {"Fiji_Sun.ovt", "old style"}, {"Someone_Else.obt", "theirs"}};
	auto update = model::planThemes(shipped, installed);
	CHECK((update.write == QStringList{"Fiji_Sun.obt"}) && update.added == 0 && update.newThemes.isEmpty());
	CHECK((update.remove == QStringList{"Fiji_Sun.ovt"})); // only our retired files; never someone else's theme
	CHECK(model::userThemesDir("/home/a/.config/obs-studio/plugin_config/fiji-suite/") == "/home/a/.config/obs-studio/themes");
	CHECK(model::userThemesDir("C:/Users/a/AppData/Roaming/obs-studio/plugin_config/fiji-suite") ==
	      "C:/Users/a/AppData/Roaming/obs-studio/themes");
}

// ---- the update check -----------------------------------------------------------------------------------
class FakeFeed final : public obs::ReleaseFeed {
public:
	model::Release release;
	int asked = 0;
	void fetchLatest(std::function<void(const model::Release &)> done) override
	{
		asked++;
		done(release);
	}
	void stop() override {}
	QString downloadPrefix() const override { return "https://github.com/ElDarki/Fiji-Suite/releases/download/"; }
};

class FakeUpdateSettings final : public obs::UpdateSettings {
public:
	bool on = true;
	QString skipped;
	bool checkOnStart() const override { return on; }
	QString skippedVersion() const override { return skipped; }
	void skipVersion(const QString &v) override { skipped = v; }
};

class FakeInstaller final : public obs::UpdateInstaller {
public:
	model::UpdatePlatform where = model::UpdatePlatform::Windows;
	QString downloadError, installError;
	QStringList calls;
	model::UpdatePlatform platform() const override { return where; }
	QString downloadFolder() const override { return "/dl"; }
	void download(const QString &url, const QString &file, const QString &sha256, std::function<void(int)> progress,
		      std::function<void(const QString &)> done) override
	{
		calls.append("download " + url.section('/', -1) + " " + file + " " + sha256.left(4));
		progress(50);
		done(downloadError);
	}
	QString install(const QString &zip) override
	{
		calls.append("install " + zip);
		return installError;
	}
	void restartObs() override { calls.append("restart"); }
	void cleanUp() override {}
	void stop() override {}
};

static model::Release releaseOf(const QString &tag)
{
	const QString base = "https://github.com/ElDarki/Fiji-Suite/releases/download/" + tag + "/";
	const QString bare = model::bareVersion(tag);
	model::Release r{tag, {}, {}};
	r.assets.append({"fiji-suite-" + bare + "-windows-x64.zip", base + "fiji-suite-" + bare + "-windows-x64.zip",
			 "sha256:" + QString(64, 'a')});
	r.assets.append({"fiji-suite-" + bare + "-linux-flatpak.flatpak", base + "fiji-suite-" + bare + "-linux-flatpak.flatpak",
			 ""});
	r.notes = "## SHA-256\n```\n" + QString(64, 'b') + "  fiji-suite-" + bare + "-linux-flatpak.flatpak\n```\n";
	return r;
}

static void test_updates()
{
	CHECK(model::isNewer("v1.2.0", "1.1.9") && model::isNewer("1.10.0", "1.9.9") && !model::isNewer("1.2.0", "1.2.0"));
	CHECK(model::isNewer("1.2.0", "1.2.0-beta1") && !model::isNewer("1.2.0-beta2", "1.2.0"));
	CHECK(model::isNewer("1.2.1+build5", "1.2.0") && !model::isNewer("1.2", "1.0.0") && !model::isNewer("nightly", "1.0.0"));
	CHECK(model::bareVersion("v0.9.0") == "0.9.0");

	const auto outcomeOf = [](const QString &tag, FakeUpdateSettings &settings, QStringList *offers = nullptr) {
		FakeFeed feed;
		feed.release = releaseOf(tag);
		FakeInstaller installer;
		controller::UpdateChecker checker(feed, settings, installer, "0.8.0");
		QObject::connect(&checker, &controller::UpdateChecker::offerUpdate,
				 [offers](const QString &latest, const QString &, bool) { if (offers) offers->append(latest); });
		checker.start();
		checker.start(); // once per start
		CHECK(feed.asked <= 1);
		return checker.outcome();
	};
	FakeUpdateSettings settings;
	QStringList offers;
	CHECK(outcomeOf("v0.9.0", settings, &offers) == "offered" && (offers == QStringList{"0.9.0"}));
	CHECK(outcomeOf("v0.8.0", settings) == "up to date" && outcomeOf("", settings) == "failed");
	settings.skipVersion("0.9.0");
	CHECK(outcomeOf("v0.9.0", settings) == "skipped" && outcomeOf("v0.9.1", settings) == "offered");
	settings.on = false;
	CHECK(outcomeOf("v0.9.1", settings) == "off");
}

static void test_update_assets()
{
	const auto release = releaseOf("v0.11.0");
	const auto zip = model::pickAsset(release, model::UpdatePlatform::Windows);
	const auto bundle = model::pickAsset(release, model::UpdatePlatform::Flatpak);
	CHECK(zip.name == "fiji-suite-0.11.0-windows-x64.zip" && bundle.name == "fiji-suite-0.11.0-linux-flatpak.flatpak");
	CHECK(model::pickAsset(release, model::UpdatePlatform::None).name.isEmpty());
	CHECK(model::pickAsset(releaseOf("v0.11.0"), model::UpdatePlatform::Windows).url.endsWith("/v0.11.0/fiji-suite-0.11.0-windows-x64.zip"));
	model::Release wrongVersion = release;
	wrongVersion.tag = "v0.12.0"; // assets named for another version are not this release's
	CHECK(model::pickAsset(wrongVersion, model::UpdatePlatform::Windows).name.isEmpty());

	CHECK(model::sha256Of(release, zip) == QString(64, 'a'));    // GitHub's digest
	CHECK(model::sha256Of(release, bundle) == QString(64, 'b')); // the release notes' sha256sum block
	model::Release noSums = release;
	noSums.notes.clear();
	CHECK(model::sha256Of(noSums, bundle).isEmpty());
	model::ReleaseAsset odd = zip;
	odd.sha256 = "sha256:xyz";
	CHECK(model::sha256Of(noSums, odd).isEmpty());

	const QString prefix = "https://github.com/ElDarki/Fiji-Suite/releases/download/";
	CHECK(model::trustedDownload(zip.url, prefix));
	CHECK(!model::trustedDownload("https://github.com/someone/else/releases/download/v1/x.zip", prefix));
	CHECK(!model::trustedDownload(prefix + "../../other/x.zip", prefix) && !model::trustedDownload(prefix + "v1/x.zip?a=b", prefix));
	CHECK(!model::trustedDownload(zip.url, ""));

	CHECK(model::flatpakInstallCommand("/home/a/Downloads/f.flatpak") == "flatpak install --user '/home/a/Downloads/f.flatpak'");
	CHECK(model::flatpakInstallCommand("/home/it's/f.flatpak") == "flatpak install --user '/home/it'\\''s/f.flatpak'");
}

static void test_update_install()
{
	struct Run {
		QStringList events;
		QString outcome;
		bool canInstall = false;
		QStringList calls;
	};
	const auto run = [](model::UpdatePlatform where, std::function<void(model::Release &, FakeInstaller &)> tweak = {}) {
		FakeFeed feed;
		feed.release = releaseOf("v0.11.0");
		FakeUpdateSettings settings;
		FakeInstaller installer;
		installer.where = where;
		if (tweak) {
			tweak(feed.release, installer);
		}
		Run r;
		controller::UpdateChecker checker(feed, settings, installer, "0.10.0");
		QObject::connect(&checker, &controller::UpdateChecker::offerUpdate,
				 [&r](const QString &, const QString &, bool can) { r.canInstall = can; });
		QObject::connect(&checker, &controller::UpdateChecker::installProgress,
				 [&r](int p) { r.events.append(QString::number(p)); });
		QObject::connect(&checker, &controller::UpdateChecker::installed, [&r] { r.events.append("installed"); });
		QObject::connect(&checker, &controller::UpdateChecker::downloaded,
				 [&r](const QString &file, const QString &command) { r.events.append(file + " | " + command); });
		QObject::connect(&checker, &controller::UpdateChecker::installFailed,
				 [&r](const QString &reason) { r.events.append("failed " + reason); });
		checker.start();
		checker.install();
		r.outcome = checker.outcome();
		r.calls = installer.calls;
		return r;
	};

	auto win = run(model::UpdatePlatform::Windows);
	CHECK(win.canInstall && win.outcome == "installed" && (win.events == QStringList{"50", "installed"}));
	CHECK((win.calls == QStringList{"download fiji-suite-0.11.0-windows-x64.zip /dl/fiji-suite-0.11.0-windows-x64.zip aaaa",
					 "install /dl/fiji-suite-0.11.0-windows-x64.zip"}));

	auto flat = run(model::UpdatePlatform::Flatpak);
	CHECK(flat.canInstall && flat.outcome == "downloaded" && flat.calls.size() == 1); // never installs itself
	CHECK(flat.events.size() == 2 &&
	      flat.events[1] == "/dl/fiji-suite-0.11.0-linux-flatpak.flatpak | flatpak install --user '/dl/fiji-suite-0.11.0-linux-flatpak.flatpak'");

	auto other = run(model::UpdatePlatform::None);
	CHECK(!other.canInstall && other.outcome == "install failed" && (other.events == QStringList{"failed unsupported"}));
	CHECK(other.calls.isEmpty());

	auto badSum = run(model::UpdatePlatform::Windows, [](model::Release &, FakeInstaller &i) { i.downloadError = "checksum"; });
	CHECK(badSum.outcome == "install failed" && badSum.events.last() == "failed checksum");
	CHECK(badSum.calls.size() == 1); // nothing installed after a bad download

	auto locked = run(model::UpdatePlatform::Windows, [](model::Release &, FakeInstaller &i) { i.installError = "permission"; });
	CHECK(locked.outcome == "install failed" && locked.events.last() == "failed permission");

	auto noSum = run(model::UpdatePlatform::Flatpak, [](model::Release &r, FakeInstaller &) { r.notes.clear(); });
	CHECK(!noSum.canInstall && (noSum.events == QStringList{"failed no checksum"}) && noSum.calls.isEmpty());

	auto elsewhere = run(model::UpdatePlatform::Windows, [](model::Release &r, FakeInstaller &) {
		r.assets[0].url = "https://example.com/fiji-suite-0.11.0-windows-x64.zip";
	});
	CHECK(!elsewhere.canInstall && (elsewhere.events == QStringList{"failed untrusted"}) && elsewhere.calls.isEmpty());

	auto missing = run(model::UpdatePlatform::Windows, [](model::Release &r, FakeInstaller &) { r.assets.removeFirst(); });
	CHECK(!missing.canInstall && (missing.events == QStringList{"failed unsupported"}));
}

// ---- Captures ----------------------------------------------------------------------------------------------
class FakeCaptures final : public obs::CapturePort {
public:
	QList<model::WindowChoice> list{{"[game.exe]: Game", "game:Game"}, {"", "hidden"}, {"[obs.exe]: OBS", 7}};
	QStringList chosen;
	QList<model::WindowChoice> windows(const QString &key) override { return key == "u1" ? list : QList<model::WindowChoice>(); }
	void chooseWindow(const QString &key, const QVariant &value) override { chosen.append(key + "=" + value.toString()); }
};

static void test_captures()
{
	CHECK(model::isCaptureKind("game_capture"));
	CHECK(model::isCaptureKind("window_capture"));
	CHECK(!model::isCaptureKind("monitor_capture"));
	CHECK(model::hookedText("game.exe", "Game") == "[game.exe]: Game");
	CHECK(model::hookedText("", "Game") == "Game");
	CHECK(model::hookedText("game.exe", "") == "[game.exe]: ");

	model::Captures captures;
	QStringList seen;
	QObject::connect(&captures, &model::Captures::added, [&](int i) { seen.append("added " + QString::number(i)); });
	QObject::connect(&captures, &model::Captures::removed, [&](int i) { seen.append("removed " + QString::number(i)); });
	QObject::connect(&captures, &model::Captures::changed, [&](int i) { seen.append("changed " + QString::number(i)); });
	captures.add("u1", "Game Capture");
	captures.add("u2", "Window Capture");
	captures.add("u1", "again");      // already listed
	captures.add("", "no key");
	captures.hooked("u2", "obs.exe", "OBS");
	captures.hooked("u2", "obs.exe", "OBS"); // no change
	captures.renamed("u1", "Game");
	captures.unhooked("u2");
	captures.unhooked("u2");               // no change
	captures.hooked("nope", "x", "y");
	captures.remove("u1");
	captures.remove("u1");
	CHECK(seen == QStringList({"added 0", "added 1", "changed 1", "changed 0", "changed 1", "removed 0"}));
	CHECK(captures.entries().size() == 1 && captures.entries()[0].name == "Window Capture" &&
	      captures.entries()[0].hooked.isEmpty());

	FakeCaptures obs;
	controller::CaptureController controller(obs);
	const auto windows = controller.windows("u1");
	CHECK(windows.size() == 2); // the unlabelled one is not offered
	controller.choose("u1", windows[0]);
	controller.choose("u1", windows[1]);
	controller.choose("", windows[0]);
	controller.choose("u1", model::WindowChoice{"no value", QVariant()});
	CHECK(obs.chosen == QStringList({"u1=game:Game", "u1=7"}));
	CHECK(controller.windows("u2").isEmpty());
}

// ---- Live Scenes -------------------------------------------------------------------------------------------
class FakeScenes final : public obs::ScenePort {
public:
	QStringList names{"Intro", "Gameplay", "BRB"};
	obs::SceneRef program;
	QStringList shown;
	QStringList sceneNames() override { return names; }
	QString uuidOf(const QString &name) override { return names.contains(name) ? "u-" + name : QString(); }
	obs::SceneRef programScene() override { return program; }
	bool showOnProgram(const obs::SceneRef &scene) override
	{
		if (!names.contains(scene.name) && scene.uuid.isEmpty()) {
			return false;
		}
		shown.append(scene.name);
		program = scene;
		return true;
	}
};

static void test_live_scenes()
{
	model::LiveScenes list;
	FakeScenes obs;
	controller::LiveScenesController live(list, obs);
	int changes = 0;
	QList<int> lives;
	QObject::connect(&list, &model::LiveScenes::changed, [&] { changes++; });
	QObject::connect(&list, &model::LiveScenes::liveChanged, [&](int i) { lives.append(i); });

	// adding checks the scene exists and keeps its uuid
	CHECK(live.addable() == QStringList({"Intro", "Gameplay", "BRB"}));
	CHECK(live.add("Gameplay"));
	CHECK(live.add("BRB"));
	CHECK(live.add("Intro"));
	CHECK(!live.add("Nope"));
	CHECK(!live.add(""));
	CHECK(list.count() == 3);
	CHECK(changes == 3);
	CHECK(list.entries()[0] == (model::LiveScene{"Gameplay", "u-Gameplay"}));

	// program follows OBS: by name, else by uuid (taking the new name)
	obs.program = {"BRB", "u-BRB"};
	live.programChanged();
	CHECK(list.live() == 1);
	obs.program = {"Be Right Back", "u-BRB"};
	live.programChanged();
	CHECK(list.live() == 1);
	CHECK(list.entries()[1].name == "Be Right Back");
	obs.program = {"Elsewhere", "u-x"};
	live.programChanged();
	CHECK(list.live() == -1);
	obs.program = {};
	live.programChanged();
	CHECK(list.live() == -1);
	CHECK(lives == QList<int>({1, -1}));

	// clicking an entry puts it on program
	CHECK(live.show(0));
	CHECK(obs.shown == QStringList({"Gameplay"}));
	CHECK(!live.show(5));
	live.programChanged();
	CHECK(list.live() == 0);

	// moving keeps the live mark on its entry, and stops at the ends
	CHECK(live.move(0, -1) == -1);
	CHECK(live.move(2, 1) == -1);
	CHECK(live.move(0, 1) == 1);
	CHECK(list.entries()[1].name == "Gameplay");
	CHECK(list.live() == 1);
	CHECK(live.move(2, -1) == 1); // Intro moves above Gameplay
	CHECK(list.live() == 2);
	CHECK(list.entries()[2].name == "Gameplay");

	// removing: the live mark moves with the list or goes
	CHECK(live.removeAt(0)); // Be Right Back
	CHECK(list.live() == 1);
	CHECK(live.remove("Gameplay"));
	CHECK(list.live() == -1);
	CHECK(!live.remove("Gameplay"));
	CHECK(!live.removeAt(-1));
	CHECK(list.count() == 1);

	// OBS renames follow; saving and loading round-trips
	list.renamed("Intro", "Opening");
	CHECK(list.entries()[0].name == "Opening");
	const auto json = list.toJson();
	CHECK(json.size() == 1 && json[0].toObject().value("uuid").toString() == "u-Intro");
	model::LiveScenes loaded;
	loaded.replaceAll(model::LiveScenes::fromJson(json));
	CHECK(loaded.entries() == list.entries());
	CHECK(loaded.live() == -1);
}

// ---- Transitions -------------------------------------------------------------------------------------------
class FakeTransitionSet final : public obs::TransitionSet {
public:
	explicit FakeTransitionSet(bool own) : own(own) {}
	bool own;
	QList<model::TransitionInfo> list;
	QString selected;
	QStringList calls;
	bool ownList() const override { return own; }
	QList<model::TransitionInfo> transitions() override { return list; }
	QString current() override { return selected; }
	void select(const QString &name) override { calls.append("select " + name); selected = name; }
	bool copyFromMain(const QString &name) override
	{
		list.append({name, true});
		selected = name;
		calls.append("copy " + name);
		return true;
	}
	bool addNew(const QString &type, const QString &name) override
	{
		calls.append("add " + type + " " + name);
		if (own) {
			list.append({name, true});
			selected = name;
		}
		return true;
	}
	bool remove(const QString &name) override
	{
		calls.append("remove " + name);
		for (int i = 0; i < list.size(); i++) {
			if (list[i].name == name) {
				list.removeAt(i);
				break;
			}
		}
		selected = list.isEmpty() ? QString() : list[0].name;
		return true;
	}
	bool rename(const QString &name, const QString &newName) override
	{
		calls.append("rename " + name + " " + newName);
		for (auto &t : list) {
			if (t.name == name) {
				t.name = newName;
			}
		}
		if (selected == name) {
			selected = newName;
		}
		return true;
	}
	void openProperties(const QString &name) override { calls.append("properties " + name); }
};

class FakeCatalog final : public obs::TransitionCatalog {
public:
	int ms = 300;
	QList<model::TransitionType> types() override { return {{"fade_transition", "Fade"}, {"swipe_transition", "Swipe"}}; }
	int duration() override { return ms; }
	void setDuration(int value) override { ms = value; }
};

static void test_transitions()
{
	using P = model::TransitionNameProblem;
	const QList<model::TransitionInfo> some{{"Cut", false}, {"Fade", true}};
	CHECK(model::transitionNameProblem("", some) == P::Empty);
	CHECK(model::transitionNameProblem("Fade", some) == P::Taken);
	CHECK(model::transitionNameProblem("Fade", some, "Fade") == P::None); // renaming to itself
	CHECK(model::transitionNameProblem("Slow fade", some) == P::None);
	const auto choices = model::copyChoices({{"Cut", false}, {"Fade", true}, {"Stinger", true}}, {{"Fade", true}});
	CHECK(choices.size() == 3 && !choices[0].enabled && !choices[1].enabled && choices[2].enabled);

	FakeCatalog catalog;
	FakeTransitionSet main(false);
	main.list = {{"Cut", false}, {"Fade", true}, {"Stinger", true}};
	main.selected = "Fade";
	controller::TransitionsController c(catalog, main);
	int lists = 0;
	QStringList currents;
	QObject::connect(&c, &controller::TransitionsController::listChanged, [&] { lists++; });
	QObject::connect(&c, &controller::TransitionsController::currentChanged, [&](const QString &n) { currents.append(n); });

	// the main canvas: OBS's own list
	CHECK(c.hasSet() && !c.ownList() && c.current() == "Fade");
	CHECK(c.copyChoices().isEmpty());
	c.select("Fade"); // already current: nothing to do
	c.select("Cut");
	CHECK(main.calls == QStringList({"select Cut"}));
	CHECK(!c.remove("Fade"));              // OBS's own transitions are removed in OBS's dock
	CHECK(!c.rename("Cut", "Hard cut"));   // no properties: not renamed
	CHECK(!c.rename("Fade", "Stinger"));   // taken
	CHECK(c.rename("Fade", "Soft"));
	CHECK(c.addNew("fade_transition", "")); // OBS's dialog names it
	c.openProperties("Cut");                // no properties
	c.openProperties("Soft");
	CHECK(main.calls == QStringList({"select Cut", "rename Fade Soft", "add fade_transition ", "properties Soft"}));
	c.setDuration(700);
	CHECK(c.duration() == 700);

	// a canvas dock's own list
	auto canvasDock = std::make_unique<QObject>();
	FakeTransitionSet canvas(true);
	canvas.list = {{"Cut", false}};
	canvas.selected = "Cut";
	lists = 0;
	currents.clear();
	c.use(&canvas, canvasDock.get());
	CHECK(lists == 1 && currents == QStringList({"Cut"}));
	CHECK(c.ownList());
	const auto copy = c.copyChoices();
	CHECK(copy.size() == 3 && !copy[0].enabled && copy[1].enabled && copy[2].enabled);
	CHECK(!c.copyFromMain("Cut"));
	CHECK(c.copyFromMain("Stinger") && c.current() == "Stinger");
	CHECK(!c.copyFromMain("Stinger")); // it has one now
	CHECK(!c.addNew("swipe_transition", "Stinger"));
	CHECK(!c.addNew("swipe_transition", ""));
	CHECK(c.addNew("swipe_transition", "Swoosh") && c.current() == "Swoosh");
	CHECK(!c.remove("Cut")); // no properties
	CHECK(c.remove("Swoosh"));
	CHECK(canvas.calls == QStringList({"copy Stinger", "add swipe_transition Swoosh", "remove Swoosh"}));
	c.obsListChanged(); // OBS's list: not this one
	CHECK(lists == 4);   // use, copy, add, remove

	// the canvas dock goes away: no set until the Scenes dock picks another canvas
	canvasDock.reset();
	CHECK(!c.hasSet() && c.transitions().isEmpty() && c.current().isEmpty());
	c.select("Cut");
	CHECK(!c.remove("Stinger"));
	c.useMain();
	CHECK(c.hasSet() && c.current() == "Cut");
	c.use(nullptr); // a canvas without a dock
	CHECK(!c.hasSet() && c.types().size() == 2);
}

// ---- Filters -----------------------------------------------------------------------------------------------
class FakeFilters final : public obs::FilterPort {
public:
	explicit FakeFilters(model::FilterList &list) : list(list) {}
	model::FilterList &list;
	model::MediaFlags flags{true, true, false};
	QStringList calls;
	int next = 1;
	model::MediaFlags sourceFlags() override { return flags; }
	QList<model::FilterType> filterTypes() override
	{
		return {{"color_filter", "Color Correction", {true, false, false}},
			{"gain_filter", "Gain", {false, true, false}},
			{"async_delay_filter", "Video Delay (Async)", {true, false, true}},
			{"old_filter", "Old", {true, false, false}, true},
			{"chroma_key_filter", "chroma Key", {true, false, false}}};
	}
	QString add(const QString &type, const QString &name) override
	{
		calls.append("add " + type + " " + name);
		const QString key = "k" + QString::number(next++);
		list.added({key, name, true});
		return key;
	}
	QString duplicate(const QString &key, const QString &name) override
	{
		calls.append("duplicate " + key + " " + name);
		const QString copy = "k" + QString::number(next++);
		list.added({copy, name, true});
		return copy;
	}
	void remove(const QString &key) override { calls.append("remove " + key); list.removed(key); }
	void rename(const QString &key, const QString &name) override { calls.append("rename " + key + " " + name); list.renamed(key, name); }
	void setEnabled(const QString &key, bool on) override { calls.append(QString("enable %1 %2").arg(key).arg(on)); list.enabledChanged(key, on); }
	void move(const QString &key, model::FilterMove m) override { calls.append(QString("move %1 %2").arg(key).arg(int(m))); }
};

static void test_filters()
{
	const model::MediaFlags video{true, false, false}, audioOnly{false, true, false}, camera{true, true, true};
	CHECK(model::filterFits(video, {true, false, false}));
	CHECK(!model::filterFits(video, {false, true, false}));     // audio filter, silent source
	CHECK(!model::filterFits(video, {true, false, true}));      // async video filter, not an async source
	CHECK(model::filterFits(camera, {true, false, true}));
	CHECK(!model::filterFits(audioOnly, {true, false, false})); // video filter, audio-only source
	CHECK(model::uniqueFilterName("Gain", {}) == "Gain");
	CHECK(model::uniqueFilterName("Gain", {"Gain", "Gain 2"}) == "Gain 3");

	model::FilterList list;
	FakeFilters obs(list);
	QStringList opened;
	controller::FiltersController c(list, obs, [&](const QString &key) { opened.append(key); });

	// no source: nothing to add
	CHECK(!c.hasSource() && c.addable().isEmpty() && !c.add("gain_filter"));

	int resets = 0;
	QObject::connect(&list, &model::FilterList::reset, [&] { resets++; });
	list.show({{"a", "Gain", true}});
	CHECK(c.hasSource() && resets == 1);

	// the add menu: fits the source, no retired types, by name
	QStringList offered;
	for (const auto &t : c.addable()) {
		offered.append(t.displayName);
	}
	CHECK(offered == QStringList({"chroma Key", "Color Correction", "Gain"}));
	CHECK(!c.add("async_delay_filter")); // does not fit
	CHECK(c.add("gain_filter"));          // "Gain" is taken
	CHECK(obs.calls.last() == "add gain_filter Gain 2" && opened.last() == "k1");
	CHECK(c.duplicate("a") && obs.calls.last() == "duplicate a Gain 3" && opened.last() == "k2");
	CHECK(!c.duplicate("nope"));

	// renaming
	CHECK(c.nameTaken("Gain 2", "Gain") && !c.nameTaken("Gain", "Gain") && !c.nameTaken("Loud", "Gain"));
	CHECK(c.rename("a", "Gain"));          // unchanged: nothing to do
	CHECK(!c.rename("a", "Gain 2"));       // taken
	CHECK(!c.rename("a", ""));
	CHECK(c.rename("a", "Loud") && list.entries()[0].name == "Loud");

	// on/off, order, remove
	c.setEnabled("a", false);
	CHECK(!list.entries()[0].enabled);
	c.move("a", model::FilterMove::Bottom);
	c.move("nope", model::FilterMove::Top);
	CHECK(c.remove("k1") && list.indexOf("k1") < 0 && !c.remove("k1"));
	CHECK(obs.calls.mid(2) == QStringList({"rename a Loud", "enable a 0", "move a 3", "remove k1"}));

	// another source, or none
	list.reordered({{"k2", "Gain 3", true}, {"a", "Loud", false}});
	CHECK(list.entries()[0].key == "k2" && resets == 2);
	list.clear();
	CHECK(!c.hasSource() && list.entries().isEmpty());
	list.added({"x", "late", true}); // a late signal for the old source
	CHECK(list.entries().isEmpty());
}

// ---- Stats -------------------------------------------------------------------------------------------------
class FakeStats final : public obs::StatsSource {
public:
	model::StatsSnapshot next;
	int samples = 0;
	model::StatsSnapshot sample() override
	{
		samples++;
		return next;
	}
};

static void test_stats()
{
	const model::StatsNames names{"Recording", "Stream", "Virtual Camera"};
	CHECK(model::outputDisplayName("Fiji Suite Output TikTok", names) == "TikTok");
	CHECK(model::outputDisplayName("fiji_multi_output_YouTube", names) == "YouTube");
	CHECK(model::outputDisplayName("adv_file_output", names) == "Recording");
	CHECK(model::outputDisplayName("rtmp multitrack video", names) == "Stream");
	CHECK(model::outputDisplayName("virtualcam_output", names) == "Virtual Camera");
	CHECK(model::outputDisplayName("decklink_output", names) == "decklink output");
	CHECK(model::encoderDisplayName("Fiji Suite Video TikTok Vertical") == "TikTok Vertical");
	CHECK(model::encoderDisplayName("advanced_video_stream") == "advanced video stream");

	model::OutputStats stats(names);
	FakeStats obs;
	controller::StatsController controller(obs, stats);

	// hidden: OBS is not asked
	CHECK(controller.tick(false).inserted == 0 && obs.samples == 0);

	// an active encoder gets a row; its first rates are not its whole total
	model::EncoderSample enc{1, "advanced_video_stream", 100, true, 1920, 1080, 5000};
	model::CanvasSample main{9, "Main", -1, 100, 9000, 3, 1920, 1080};
	obs.next.encoders = {enc};
	obs.next.canvases = {main};
	auto u = controller.tick(true);
	CHECK(u.inserted == 1 && stats.rows().size() == 1);
	CHECK(stats.rows()[0].encodedFps == 0 && stats.rows()[0].encodedFrames == 5000);
	CHECK(stats.rows()[0].canvasName == "Main" && stats.rows()[0].canvasFps == 0 && stats.rows()[0].skippedFrames == 3);

	// a second later: the stream output claims the encoder's row
	enc.frames = 5060;
	main.frames = 9060;
	model::OutputSample stream{50, "adv_stream", true, true, {enc}, 0, 1000000, 4000, 2, 0};
	obs.next.encoders = {enc};
	obs.next.canvases = {main};
	obs.next.outputs = {stream};
	u = controller.tick(true);
	CHECK(u.inserted == 0 && stats.rows().size() == 1);
	const auto &row = stats.rows()[0];
	CHECK(row.outputName == "Stream" && row.encodedFps == 60 && row.canvasFps == 60);
	CHECK(row.outputBitrate == 0 && row.outputFps == 0); // claimed this second: counted from here
	CHECK(row.droppedFrames == 2);

	// the next second: rates from the counters
	enc.frames = 5120;
	stream.bytes += 750000; // 6000 kbit
	stream.frames += 60;
	stream.videoEncoders = {enc};
	obs.next.encoders = {enc};
	obs.next.outputs = {stream};
	u = controller.tick(true);
	CHECK(stats.rows()[0].outputBitrate == 6000 && stats.rows()[0].outputFps == 60 && stats.rows()[0].encodedFps == 60);
	CHECK(u.firstChanged == 0 && u.lastChanged == 0);

	// a raw output (the virtual camera) gets a row of its own, matched to its canvas by video
	model::OutputSample vcam{60, "virtualcam_output", false, true, {}, 100, 0, 300, 0, 0};
	obs.next.outputs = {stream, vcam};
	u = controller.tick(true);
	CHECK(u.inserted == 1 && stats.rows()[1].outputName == "Virtual Camera" && stats.rows()[1].canvasName == "Main");

	// nothing reports for a row: its rates fall to zero, the row stays
	obs.next = {};
	u = controller.tick(true);
	CHECK(stats.rows().size() == 2 && stats.rows()[0].outputBitrate == 0 && stats.rows()[0].encodedFps == 0);

	// an inactive output adds nothing
	model::OutputSample idle{70, "Fiji Suite Output Idle", true, false, {}, 0, 0, 0, 0, 0};
	obs.next.outputs = {idle};
	CHECK(controller.tick(true).inserted == 0);

	// hiding the dock drops the rows
	u = controller.tick(false);
	CHECK(u.reset && stats.rows().isEmpty());
	CHECK(!controller.tick(false).reset);
}

// ---- Multiview -------------------------------------------------------------------------------------------------
static void test_multiview()
{
	model::MultiviewOutput stream{"Stream", "stream", "rtmp://live.twitch.tv/app", "", true};
	model::MultiviewOutput tiktok{"TikTok", "stream", "rtmp://tiktok", "Vertical"};
	model::MultiviewOutput rec{"Local", "record", "", ""};
	CHECK(model::outputOnTile(stream, "Main", true) && !model::outputOnTile(stream, "Vertical", false));
	CHECK(model::outputOnTile(rec, "Main", true)); // no canvas: the main one
	CHECK(model::outputOnTile(tiktok, "Vertical", false) && !model::outputOnTile(tiktok, "Vertical", true));
	CHECK(!model::outputOnTile(tiktok, "Other", false));

	CHECK(model::multiviewColumns(0) == 1 && model::multiviewColumns(1) == 1 && model::multiviewColumns(2) == 2);
	CHECK(model::multiviewColumns(4) == 2 && model::multiviewColumns(5) == 3 && model::multiviewColumns(10) == 4);
	CHECK(model::liveTime(65) == "01:05" && model::liveTime(3725) == "01:02:05" && model::liveTime(86400 + 5) == "00:05");

	model::TileOutputs vertical("Vertical", false);
	auto u = vertical.update({stream, tiktok, rec}, 0);
	CHECK(u.chips.size() == 1 && u.chips[0].name == "TikTok" && u.chips[0].state == model::ChipState::Idle);
	CHECK(!u.live && u.gone.isEmpty());

	tiktok.active = true;
	tiktok.liveSeconds = 30;
	tiktok.totalBytes = 750000; // 6000 kbit over the next second
	u = vertical.update({tiktok}, 1000);
	CHECK(u.live && u.chips[0].state == model::ChipState::Live && u.chips[0].showRate && u.chips[0].kbps == 6000);
	CHECK(u.chips[0].droppedPercent < 0 && !u.chips[0].warning);

	tiktok.totalBytes += 500000;
	tiktok.totalFrames = 1000;
	tiktok.droppedFrames = 5; // 0.5 %: shown, no warning
	u = vertical.update({tiktok}, 2000);
	CHECK(u.chips[0].kbps == 4000 && qAbs(u.chips[0].droppedPercent - 0.5) < 1e-9 && !u.chips[0].warning);
	tiktok.droppedFrames = 20; // 2 %: a warning
	u = vertical.update({tiktok}, 3000);
	CHECK(u.chips[0].warning && u.chips[0].kbps == 0);

	tiktok.reconnecting = true;
	u = vertical.update({tiktok}, 4000);
	CHECK(u.chips[0].state == model::ChipState::Reconnecting && u.chips[0].warning && !u.live);

	model::MultiviewOutput local{"Local", "record", "", "Vertical", false, true};
	u = vertical.update({local}, 5000);
	CHECK(u.gone == QStringList({"TikTok"}) && u.live && !u.chips[0].showRate);
}

// ---- starting outputs one after another ----------------------------------------------------------------------
class FakeStartables final : public obs::StartableOutputs {
public:
	QStringList tried;
	QSet<QString> refuse;    // these cannot start now
	QSet<QString> liveAtOnce; // these are live already
	QHash<QString, std::function<void()>> pending;
	bool startOutput(const QString &id, std::function<void()> onLive) override
	{
		tried.append(id);
		if (refuse.contains(id)) {
			return false;
		}
		if (liveAtOnce.contains(id)) {
			onLive();
		} else {
			pending.insert(id, onLive);
		}
		return true;
	}
	void live(const QString &id) { pending.take(id)(); }
};

static void test_output_sequence()
{
	model::StartSequence s;
	s.reset({"a", "b", "c"});
	CHECK(s.current() == "a");
	s.accepted();
	CHECK(s.current() == "b" && s.refused() && s.current() == "c");
	s.accepted();
	CHECK(s.current() == "b" && !s.refused() && s.empty()); // b refused for a whole round: given up
	CHECK((model::groupsOf({"", "Phones", "PC", "Phones"}) == QStringList{"Phones", "PC"}));

	FakeStartables outputs;
	controller::OutputSequencer sequencer(outputs);
	QStringList gaveUp;
	QObject::connect(&sequencer, &controller::OutputSequencer::gaveUp, [&](const QStringList &ids) { gaveUp = ids; });
	outputs.liveAtOnce = {"main:stream"};
	outputs.refuse = {"output:Busy"};
	sequencer.start({"main:stream", "output:TikTok", "output:Busy", "output:Shorts"});
	CHECK((outputs.tried == QStringList{"main:stream"})); // the next waits until this one is live (queued)
	settle();
	CHECK((outputs.tried == QStringList{"main:stream", "output:TikTok"})); // one at a time: TikTok is not live yet
	outputs.live("output:TikTok");
	settle();
	CHECK((outputs.tried == QStringList{"main:stream", "output:TikTok", "output:Busy", "output:Shorts"}));
	outputs.refuse.remove("output:Busy");
	outputs.live("output:Shorts");
	settle();
	CHECK(outputs.tried.last() == "output:Busy" && sequencer.waiting().isEmpty()); // tried again, and it started
	outputs.refuse = {"output:A", "output:B"};
	sequencer.start({"output:A", "output:B"});
	CHECK((gaveUp == QStringList{"output:A", "output:B"}) && sequencer.waiting().isEmpty());
	sequencer.start({"output:C", "output:D"});
	sequencer.stop(); // a stop: what still waits is forgotten, and C's going live starts nothing
	outputs.live("output:C");
	settle();
	CHECK(!outputs.tried.contains("output:D"));
}

// ---- streaming platforms ---------------------------------------------------------------------------------------
static void test_stream_platforms()
{
	CHECK(model::isTwitchServer("rtmp://live.twitch.tv/app"));
	CHECK(model::isTwitchServer("rtmps://ingest.global-contribute.live-video.net/app"));
	CHECK(!model::isTwitchServer("rtmp://a.rtmp.youtube.com/live2"));
	CHECK(model::platformOf("rtmp://a.rtmp.youtube.com/live2") == "youtube");
	CHECK(model::platformOf("rtmps://fa723fc1b171.global-contribute.live-video.net/app") == "kick");
	CHECK(model::platformOf("rtmp://push.tiktokcdn.com/x") == "tiktok");
	CHECK(model::platformOf("rtmps://live-api-s.facebook.com:443/rtmp/") == "facebook");
	CHECK(model::platformOf("rtmp://livepush.trovo.live/live/") == "trovo");
	CHECK(model::platformOf("srt://my.own.server:9000") == "unknown");
}

// ---- fitting a canvas into a preview ---------------------------------------------------------------------------
static void test_display_fit()
{
	int x = 0, y = 0;
	float scale = 0;
	model::scaleAndCenter(1920, 1080, 960, 1080, x, y, scale); // a tall window: full width, centred vertically
	CHECK(scale == 0.5f && x == 0 && y == 270);
	model::scaleAndCenter(1080, 1920, 1920, 1080, x, y, scale); // a vertical canvas in a wide window
	CHECK(qAbs(scale - 0.5625f) < 1e-6 && x == 657 && y == 0);
	model::scaleAndCenter(1920, 1080, 1920, 1080, x, y, scale);
	CHECK(scale == 1.0f && x == 0 && y == 0);
	model::centerAtScale(1920, 1080, 1000, 1000, x, y, 0.25f);
	CHECK(x == 260 && y == 365);
}

// ---- the deck pages' files -------------------------------------------------------------------------------------
static void test_web_files()
{
	CHECK(model::isWebFileName("board.html") && model::isWebFileName("deck-engine.js") && model::isWebFileName("a_b-1.css"));
	CHECK(!model::isWebFileName("../bot.env") && !model::isWebFileName(".hidden") && !model::isWebFileName("sub/dir.js"));
	CHECK(!model::isWebFileName("") && !model::isWebFileName("C:\\x"));
	CHECK(model::webContentType("board.html") == "text/html; charset=utf-8");
	CHECK(model::webContentType("x.woff2") == "font/woff2" && model::webContentType("x.bin") == "application/octet-stream");
}

// ---- property forms --------------------------------------------------------------------------------------------
static void test_property_form()
{
	model::Field a, b, group, inner;
	a.name = "a";
	b.name = "b";
	b.visible = false;
	inner.name = "inner";
	group.name = "group";
	group.kind = model::FieldKind::Group;
	group.children = {inner};
	const auto before = model::visibilityOf({a, b, group});
	CHECK(before.size() == 4 && before.value("a") && !before.value("b") && before.value("inner"));

	QHash<QString, bool> after = before;
	after["b"] = true;     // shown now
	after["inner"] = false; // hidden now
	after.remove("a");      // gone: counts as hidden
	after["new"] = true;    // a new visible field
	auto changes = model::visibilityChanges(before, after);
	CHECK(changes.size() == 4 && changes.value("b") && !changes.value("inner") && !changes.value("a") && changes.value("new"));
	CHECK(model::visibilityChanges(before, before).isEmpty());

	CHECK(model::isOpenableUrl("https://obsproject.com/help"));
	CHECK(model::isOpenableUrl("http://localhost:8080/"));
	CHECK(!model::isOpenableUrl("file:///etc/passwd") && !model::isOpenableUrl("javascript:alert(1)") && !model::isOpenableUrl(""));
}

// ---- the Transform dock's rules --------------------------------------------------------------------------------
static void test_item_transform()
{
	using namespace model;
	CHECK(alignmentAt(0) == (AlignTop | AlignLeft) && alignmentAt(4) == AlignCenter && alignmentAt(8) == (AlignBottom | AlignRight));
	for (int i = 0; i < 9; i++) {
		CHECK(indexOfAlignment(alignmentAt(i)) == i);
	}
	CHECK(indexOfAlignment(AlignLeft | AlignRight) == 0); // not one of the nine
	CHECK(alignmentRatio(AlignCenter).x == 0.5 && alignmentRatio(AlignRight | AlignBottom).y == 1.0 &&
	      alignmentRatio(AlignLeft | AlignTop).x == 0.0);
	// the list follows OBS's obs_bounds_type order, so the index is the value (it did not before: Stretch and
	// "max only" were swapped)
	const auto keys = boundsLocaleKeys();
	CHECK(keys.size() == 7 && keys[int(Bounds::Stretch)].endsWith("Stretch") && keys[int(Bounds::MaxOnly)].endsWith("MaxOnly"));
	CHECK(!boundsControls(Bounds::None).size && !boundsControls(Bounds::None).alignment);
	CHECK(boundsControls(Bounds::Stretch).size && !boundsControls(Bounds::Stretch).alignment);
	CHECK(boundsControls(Bounds::ScaleOuter).cropToBounds && !boundsControls(Bounds::ScaleInner).cropToBounds);
}

// ---- an output's settings, as the Outputs dock reads them --------------------------------------------------------
static void test_output_info()
{
	model::OutputInfo o;
	o.type = "stream";
	CHECK(model::isStreamOutput(o) && !model::isRecordOutput(o));
	o.type = "backtrack";
	CHECK(!model::isStreamOutput(o) && model::isRecordOutput(o));
	o.type = "ffmpeg";
	CHECK(model::isStreamOutput(o) && !model::isRecordOutput(o)); // an FFmpeg output sending to a server
	o.saveFile = true;
	CHECK(!model::isStreamOutput(o) && model::isRecordOutput(o));
	o.type = "virtual_cam";
	CHECK(!model::isStreamOutput(o) && !model::isRecordOutput(o));

	CHECK(model::canvasLabel(o, "Main") == "Main");
	o.canvas = "Vertical";
	CHECK(model::canvasLabel(o, "Main") == "Vertical");
	o.encoderCanvases = {"", "Vertical", ""};
	CHECK(model::canvasLabel(o, "Main") == "Main, Vertical");

	CHECK(model::elapsedLabel(65000) == "01:05" && model::elapsedLabel(3725000) == "01:02:05");
}

// ---- settings trees with OBS data's semantics --------------------------------------------------------------------
static void test_data()
{
	model::Data d;
	CHECK(d.getString("missing").isEmpty() && d.getInt("missing") == 0 && !d.getBool("missing") && d.getObj("missing").isNull());
	d.setDefaultInt("port", 28190);
	CHECK(d.getInt("port") == 28190 && !d.hasUserValue("port"));
	d.setInt("port", 4455);
	CHECK(d.getInt("port") == 4455 && d.hasUserValue("port"));
	d.erase("port");
	CHECK(d.getInt("port") == 28190);

	// shared: an item changed through any handle is changed everywhere
	model::DataArray outputs;
	model::Data stream;
	stream.setString("name", "TikTok");
	outputs.append(stream);
	d.setArray("outputs", outputs);
	d.getArray("outputs").item(0).setString("group", "Phones");
	CHECK(stream.getString("group") == "Phones");
	CHECK(d.getArray("outputs").item(5).isNull() && d.getArray("outputs").count() == 1);

	// a copy is not shared
	model::Data copy = d.copy();
	copy.getArray("outputs").item(0).setString("group", "PC");
	CHECK(stream.getString("group") == "Phones");

	// JSON as OBS writes it: values set, in the order set, defaults left out
	d.setBool("on", true);
	d.setDouble("ratio", 0.5);
	const QJsonObject json = d.toJson();
	CHECK(!json.contains("port") && json.value("on").toBool() && json.value("ratio").toDouble() == 0.5);
	CHECK(json.keys().contains("outputs") && json.value("outputs").toArray().at(0).toObject().value("name").toString() == "TikTok");
	const model::Data back = model::Data::fromJson(json);
	CHECK(back.getArray("outputs").item(0).getString("group") == "Phones" && back.getBool("on") && back.getDouble("ratio") == 0.5);
	CHECK(model::Data::fromJson(QJsonObject{{"bitrate", 6000}}).getInt("bitrate") == 6000);

	model::Data over;
	over.setString("name", "Other");
	over.setObj("nested", model::Data::fromJson(QJsonObject{{"x", 1}}));
	model::Data target = model::Data::fromJson(QJsonObject{{"name", "Mine"}, {"keep", true}});
	target.apply(over);
	CHECK(target.getString("name") == "Other" && target.getBool("keep") && target.getObj("nested").getInt("x") == 1);
	over.getObj("nested").setInt("x", 2);
	CHECK(target.getObj("nested").getInt("x") == 1); // applied as a copy
}

// ---- Reactive image ----------------------------------------------------------------------------------------
static void test_reaction()
{
	CHECK(model::levelFromDb(-80) == 0 && model::levelFromDb(0) == 1 && model::levelFromDb(-30) == 0.5);
	model::ReactionBounce bounce;
	bounce.maxHeight = 40;
	bounce.strength = 1.0;
	CHECK(model::bounceHeight(0.5, bounce) == 20 && model::bounceHeight(2.0, bounce) == 40);
	bounce.enabled = false;
	CHECK(model::bounceHeight(1.0, bounce) == 0);
	model::ReactionGlow glow;
	CHECK(model::glowAmount(1.0, glow) == 0);
	glow.enabled = true;
	glow.strength = 2.0;
	CHECK(model::glowAmount(0.3, glow) > 0.59 && model::glowAmount(0.9, glow) == 1.0);
	CHECK(model::easeToward(0, 10, 16, 0) == 10);
	const double eased = model::easeToward(0, 10, 16, 0.5);
	CHECK(eased > 0 && eased < 10);
	CHECK(model::easeToward(3, 10, 0, 0.5) == 3);

	// the profile round-trips, and bad values are clamped instead of refused
	model::ReactionProfile profile;
	profile.id = "p1";
	profile.name = "Fiji";
	profile.audioSource = "Mic";
	profile.useLoud = true;
	profile.talking.image = "/pics/talk.gif";
	profile.talking.y = -12;
	profile.talking.loop = false;
	profile.glow.enabled = true;
	profile.glow.color = "#ff00aa";
	const auto again = model::ReactionProfile::fromJson(profile.toJson());
	CHECK(again.id == "p1" && again.audioSource == "Mic" && again.useLoud && again.talking.image == "/pics/talk.gif");
	CHECK(again.talking.y == -12 && !again.talking.loop && again.glow.enabled && again.glow.color == "#ff00aa");
	const auto bad = model::ReactionProfile::fromJson(QJsonObject{
		{"id", "x"}, {"bounce", QJsonObject{{"strength", 99}}}, {"idle", QJsonObject{{"scale", -4}}},
		{"thresholds", QJsonObject{{"talk", 0.6}, {"loud", 0.2}, {"hold_ms", -5}}}});
	CHECK(bad.bounce.strength == 2 && bad.idle.scale == 0.05 && bad.thresholds.loud == 0.6 && bad.thresholds.holdMs == 0);

	MemoryStore store;
	model::ReactionProfiles profiles(store);
	int changed = 0;
	QObject::connect(&profiles, &model::ReactionProfiles::profilesChanged, [&] { changed++; });
	profiles.load();
	CHECK(profiles.profiles().isEmpty());
	model::ReactionProfile fresh;
	const auto saved = profiles.save(fresh);
	CHECK(!saved.id.isEmpty() && saved.name == "Reaction" && profiles.profiles().size() == 1 && changed == 1);
	auto edited = saved;
	edited.name = "Renamed";
	profiles.save(edited);
	CHECK(profiles.profiles().size() == 1 && profiles.profiles()[0].name == "Renamed" && store.saves == 2);
	model::ReactionProfiles reloaded(store);
	reloaded.load();
	CHECK(reloaded.find(saved.id) && reloaded.profiles()[0].name == "Renamed");
	CHECK(!profiles.remove("nope") && profiles.remove(saved.id) && profiles.profiles().isEmpty() && changed == 3);

	// the state machine: thresholds, hysteresis and the hold timer
	using state::ReactionState;
	state::ReactionStateMachine machine;
	state::ReactionTuning tuning;
	tuning.talk = 0.1;
	tuning.loud = 0.5;
	tuning.hysteresis = 0.02;
	tuning.holdMs = 200;
	machine.setTuning(tuning);
	CHECK(machine.state() == ReactionState::Idle);
	CHECK(!machine.tick(0.05, 16) && machine.state() == ReactionState::Idle);
	CHECK(machine.tick(0.2, 16) && machine.state() == ReactionState::Talking);
	CHECK(!machine.tick(0.9, 16) && machine.state() == ReactionState::Talking); // loud picture is off
	tuning.useLoud = true;
	machine.setTuning(tuning);
	CHECK(machine.tick(0.9, 16) && machine.state() == ReactionState::Loud);
	CHECK(!machine.tick(0.3, 100) && machine.state() == ReactionState::Loud); // not yet held long enough
	CHECK(!machine.tick(0.9, 16) && machine.quietMs() == 0);                  // a loud peak resets the timer
	CHECK(!machine.tick(0.3, 150) && machine.tick(0.3, 100) && machine.state() == ReactionState::Talking);
	CHECK(!machine.tick(0.09, 300) && machine.state() == ReactionState::Talking); // inside the hysteresis band
	CHECK(!machine.tick(0.05, 150) && machine.tick(0.05, 100) && machine.state() == ReactionState::Idle);
	machine.force(ReactionState::Loud);
	CHECK(machine.forced() && machine.state() == ReactionState::Loud);
	CHECK(!machine.tick(0.0, 5000) && machine.state() == ReactionState::Loud);
	machine.release();
	CHECK(machine.tick(0.0, 16) || machine.tick(0.0, 300));
	CHECK(machine.state() != ReactionState::Loud);

	// a profile starts above a typical mic noise floor
	CHECK(model::ReactionProfile().thresholds.talk == 0.2 && model::ReactionProfile::fromJson({}).thresholds.talk == 0.2);
	CHECK(state::ReactionTuning().talk == 0.2);

	// a save the disk refused is reported, and the change still holds in memory
	class RefusingStore final : public model::LocalStore {
	public:
		QJsonObject load(const QString &) const override { return {}; }
		bool save(const QString &, const QJsonObject &) override { return false; }
	};
	RefusingStore refusing;
	model::ReactionProfiles unlucky(refusing);
	controller::ReactionController unluckyHandler(unlucky);
	const auto refused = unluckyHandler.handle({"reaction.save", QJsonObject{{"profile", QJsonObject{{"name", "A"}}}}, {}, {}});
	CHECK(!refused.ok && refused.code == "OBS_ERROR" && !unlucky.lastSaveOk() && unlucky.profiles().size() == 1);
	CHECK(refused.result.value("profile").toObject().value("name").toString() == "A");

	// the controller
	MemoryStore store2;
	model::ReactionProfiles library(store2);
	controller::ReactionController handler(library);
	QList<QPair<QString, int>> previews;
	QObject::connect(&handler, &controller::ReactionController::previewChanged,
			 [&](const QString &id, int state) { previews.append({id, state}); });
	controller::Command save{"reaction.save", QJsonObject{{"profile", QJsonObject{{"name", "A"}}}}, {}, {}};
	const auto savedResult = handler.handle(save);
	CHECK(savedResult.ok);
	const QString id = savedResult.result.value("profile").toObject().value("id").toString();
	CHECK(!id.isEmpty() && library.find(id));
	CHECK(!handler.handle({"reaction.save", QJsonObject{}, {}, {}}).ok);
	CHECK(handler.handle({"reaction.list", QJsonObject{}, {}, {}}).result.value("profiles").toArray().size() == 1);
	CHECK(handler.handle({"reaction.preview", QJsonObject{{"id", id}, {"state", "loud"}}, {}, {}}).ok);
	CHECK(handler.handle({"reaction.preview", QJsonObject{{"id", id}, {"state", ""}}, {}, {}}).ok);
	CHECK(!handler.handle({"reaction.preview", QJsonObject{{"id", id}, {"state", "angry"}}, {}, {}}).ok);
	CHECK(handler.handle({"reaction.preview", QJsonObject{{"id", "nope"}, {"state", "idle"}}, {}, {}}).code == "NOT_FOUND");
	CHECK(previews.size() == 2 && previews[0].second == 2 && previews[1].second == -1);
	CHECK(handler.handle({"reaction.delete", QJsonObject{{"id", id}}, {}, {}}).ok && library.profiles().isEmpty());
	CHECK(handler.handle({"reaction.delete", QJsonObject{{"id", id}}, {}, {}}).code == "NOT_FOUND");
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	test_link_states();
	test_dispatcher();
	test_envelope();
	test_acl();
	test_acl_hello_timeout();
	test_handler_rejects_bad_payloads();
	test_deck_model();
	test_key_states();
	test_deck_toggles();
	test_deck_controller();
	test_output_targets();
	test_output_states();
	test_output_controller();
	test_themes();
	test_updates();
	test_update_assets();
	test_update_install();
	test_data();
	test_output_info();
	test_item_transform();
	test_property_form();
	test_web_files();
	test_display_fit();
	test_stream_platforms();
	test_captures();
	test_live_scenes();
	test_transitions();
	test_filters();
	test_stats();
	test_multiview();
	test_output_sequence();
	test_reaction();
	if (failures) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("core: all checks passed\n");
	return 0;
}
