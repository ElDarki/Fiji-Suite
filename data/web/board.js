// The deck board: decks as tabs above a tray of keys; a key presses on the way down.
// "?view" in the address hides editing (used by the bot's press-only link); "?embed" is the bot's dashboard frame.
// A toggle key switches on or off with each press (the plugin keeps which are on). A hold key ("hold": a risky key
// like End stream) fires only once it has been held down for a second; letting go early or sliding off cancels.
(() => {
  const { el } = Fiji;
  const viewOnly = new URLSearchParams(location.search).has("view");
  const HOLD_MS = 1000;
  const calm = matchMedia("(prefers-reduced-motion: reduce)");
  let decks = [];
  let running = new Set();
  let on = new Set();
  let current = "";
  try { current = localStorage.getItem("fiji-deck") || ""; } catch (error) { /* ignore */ }

  const ids = (list) => (list || []).map((r) => (typeof r === "string" ? r : r && r.button)).filter(Boolean);

  function press(button) {
    return Fiji.call("press_button", { button: button.id })
      .then((reply) => { if (reply && reply.success === false && reply.error) Fiji.toast(reply.error, true); })
      .catch((error) => Fiji.toast(error.message, true));
  }
  function release(button) {
    // a toggle switches on its next press; any other key with a release list runs it when let go
    if (!button.toggle && (button.release || []).length) Fiji.call("release_button", { button: button.id }).catch(() => {});
  }

  function paint(node, id) {
    node.classList.toggle("is-active", running.has(id));
    if (node.classList.contains("is-toggle")) {
      node.classList.toggle("is-on", on.has(id));
      node.setAttribute("aria-pressed", on.has(id) ? "true" : "false");
    }
  }

  // Press and hold: a ring fills for a second (no animation when motion is reduced: it shows "Let go" when ready).
  function holdKey(node, button) {
    const hint = node.querySelector(".khint");
    let started = 0;
    let frame = 0;
    let armed = false;
    const ring = (share) => node.style.setProperty("--hold", String(share));
    const cancel = () => {
      cancelAnimationFrame(frame);
      started = 0;
      armed = false;
      node.classList.remove("pressed", "is-holding", "is-armed");
      hint.textContent = "Hold";
      ring(0);
    };
    const step = () => {
      const share = Math.min(1, (performance.now() - started) / HOLD_MS);
      ring(calm.matches ? (share < 1 ? 0 : 1) : share);
      if (share < 1) { frame = requestAnimationFrame(step); return; }
      armed = true;
      node.classList.add("is-armed");
      hint.textContent = "Let go";
    };
    const begin = () => {
      if (started) return;
      started = performance.now();
      node.classList.add("pressed", "is-holding");
      frame = requestAnimationFrame(step);
    };
    const finish = () => {
      if (!started) return;
      const fire = armed;
      cancel();
      if (fire) press(button).then(() => release(button));
    };
    node.addEventListener("pointerdown", (event) => { node.setPointerCapture(event.pointerId); begin(); });
    node.addEventListener("pointerup", finish);
    node.addEventListener("pointercancel", cancel);
    // sliding off cancels (pointer capture keeps the events coming, so check where the pointer is)
    node.addEventListener("pointermove", (event) => {
      if (!started) return;
      const box = node.getBoundingClientRect();
      if (event.clientX < box.left || event.clientX > box.right || event.clientY < box.top || event.clientY > box.bottom) cancel();
    });
    node.addEventListener("keydown", (event) => {
      if ((event.key === "Enter" || event.key === " ") && !event.repeat) { event.preventDefault(); begin(); }
    });
    node.addEventListener("keyup", (event) => { if (event.key === "Enter" || event.key === " ") finish(); });
    node.addEventListener("blur", cancel);
  }

  function keyNode(button) {
    const node = Fiji.key(button);
    paint(node, button.id);
    if (button.hold) {
      holdKey(node, button);
      return Fiji.place(node, button.x, button.y, button.w, button.h);
    }
    // press on the way down and release on the way up, so buttons with a release list work
    node.addEventListener("pointerdown", (event) => {
      node.setPointerCapture(event.pointerId);
      node.classList.add("pressed");
      press(button);
    });
    node.addEventListener("pointerup", () => { node.classList.remove("pressed"); release(button); });
    node.addEventListener("pointercancel", () => node.classList.remove("pressed"));
    // the keyboard presses too
    node.addEventListener("keydown", (event) => {
      if ((event.key === "Enter" || event.key === " ") && !event.repeat) {
        event.preventDefault();
        press(button);
      }
    });
    return Fiji.place(node, button.x, button.y, button.w, button.h);
  }

  function render() {
    const deck = decks.find((d) => d.id === current) || decks[0];
    document.getElementById("tabs").replaceChildren(...decks.map((d) => el("button", {
      type: "button",
      role: "tab",
      "aria-selected": deck && d.id === deck.id ? "true" : "false",
      onclick: () => { current = d.id; try { localStorage.setItem("fiji-deck", d.id); } catch (error) { /* ignore */ } render(); },
    }, Fiji.tabTag(d.color), d.name || "Deck")));
    document.getElementById("actions").replaceChildren(...[
      Fiji.moodButton(),
      deck ? el("button", { type: "button", class: "btn", onclick: () => Fiji.call("stop_button", { button: "all" }) },
        Fiji.icon("stop"), "Stop all") : null,
      viewOnly ? null : el("a", { class: "btn btn-primary", href: Fiji.link("editor.html" + (deck ? "#" + encodeURIComponent(deck.id) : "")) },
        Fiji.icon("edit"), "Edit deck"),
    ].filter(Boolean));
    const tray = document.getElementById("deck");
    if (!deck) {
      tray.hidden = true;
      let empty = document.getElementById("empty");
      if (!empty) {
        empty = el("div", { class: "empty", id: "empty" });
        tray.after(empty);
      }
      empty.replaceChildren(...[el("div", {}, "No decks yet. Make one, and your keys appear here."),
        viewOnly ? null : el("a", { class: "btn btn-primary", href: Fiji.link("editor.html") }, Fiji.icon("plus"), "Make a deck")].filter(Boolean));
      return;
    }
    document.getElementById("empty")?.remove();
    tray.hidden = false;
    Fiji.fitKeys(tray, Math.max(1, deck.columns || 5), Math.max(1, deck.rows || 3));
    tray.replaceChildren(...(deck.buttons || []).map(keyNode));
  }

  async function load() {
    const [all, state] = await Promise.all([Fiji.call("get_decks"), Fiji.call("get_deck_state")]);
    decks = all.decks || [];
    running = new Set(ids(state.running));
    on = new Set(ids(state.on));
    render();
  }

  Fiji.listen(({ event, data }) => {
    if (event === "decks_changed") {
      load();
    } else if (event === "button_state") {
      data.running ? running.add(data.button) : running.delete(data.button);
      if (typeof data.on === "boolean") data.on ? on.add(data.button) : on.delete(data.button);
      const node = document.querySelector(`.key[data-id="${CSS.escape(data.button)}"]`);
      if (node) paint(node, data.button);
    } else if (event === "deck_notification") {
      Fiji.toast(data.text);
    }
  });

  load().catch((error) => {
    const tray = document.getElementById("deck");
    tray.hidden = true;
    tray.after(el("div", { class: "empty", id: "empty" }, "OBS isn't answering right now. Check that OBS is open, then reload this page.",
      el("div", { class: "hint" }, error.message)));
  });
})();
