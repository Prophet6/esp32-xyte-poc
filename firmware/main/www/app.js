/* SoftAP multi-tab onboarding */
(function () {
  const $ = (id) => document.getElementById(id);

  let unlocked = { wifi: true, xyte: false, gpio: false };
  let active = "wifi";
  let wifiComplete = false;
  let xyteComplete = false;

  function showTab(name) {
    if (!unlocked[name] && name !== active) return;
    active = name;
    document.querySelectorAll(".tab").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.tab === name);
    });
    document.querySelectorAll(".panel").forEach((p) => {
      const on = p.id === "panel-" + name;
      p.classList.toggle("active", on);
      p.hidden = !on;
    });
  }

  function refreshTabLocks() {
    $("tab-xyte").disabled = !unlocked.xyte;
    $("tab-gpio").disabled = !unlocked.gpio;
  }

  document.querySelectorAll(".tab").forEach((btn) => {
    btn.addEventListener("click", () => {
      if (!btn.disabled) showTab(btn.dataset.tab);
    });
  });

  /* ---- modal validation (5–10s) ---- */
  let modalTimer = null;
  function openModal(title, body) {
    $("modal").hidden = false;
    $("modal-title").textContent = title;
    $("modal-body").textContent = body;
    $("modal-close").hidden = true;
    $("modal-bar").style.width = "0%";
  }
  function closeModal() {
    $("modal").hidden = true;
    if (modalTimer) clearInterval(modalTimer);
    modalTimer = null;
  }
  $("modal-close").addEventListener("click", closeModal);

  async function validateWifiConnection() {
    const durationMs = 8000;
    const start = Date.now();
    openModal("Validating Wi‑Fi", "Associating and waiting for IP…");
    return new Promise((resolve) => {
      modalTimer = setInterval(async () => {
        const elapsed = Date.now() - start;
        const pct = Math.min(100, (elapsed / durationMs) * 100);
        $("modal-bar").style.width = pct + "%";
        try {
          const st = await fetch("/api/wifi/status").then((r) => r.json());
          $("modal-body").textContent =
            "State: " + st.state + (st.ip ? " · IP " + st.ip : "") + (st.error ? " · " + st.error : "");
          if (st.has_ip && elapsed >= 5000) {
            clearInterval(modalTimer);
            modalTimer = null;
            $("modal-bar").style.width = "100%";
            $("modal-title").textContent = "Connected";
            $("modal-body").textContent = "Got IP " + st.ip;
            setTimeout(() => {
              closeModal();
              resolve(true);
            }, 600);
            return;
          }
          if (st.state === "failed" && elapsed >= 3000) {
            clearInterval(modalTimer);
            modalTimer = null;
            $("modal-title").textContent = "Connection failed";
            $("modal-close").hidden = false;
            resolve(false);
            return;
          }
        } catch (e) {
          $("modal-body").textContent = "Status poll error";
        }
        if (elapsed >= durationMs) {
          clearInterval(modalTimer);
          modalTimer = null;
          $("modal-title").textContent = "Timed out";
          $("modal-body").textContent = "No IP within validation window.";
          $("modal-close").hidden = false;
          resolve(false);
        }
      }, 400);
    });
  }

  /* ---- Wi-Fi tab ---- */
  $("btn-scan").addEventListener("click", async () => {
    $("btn-scan").disabled = true;
    try {
      const list = await fetch("/api/wifi/scan").then((r) => r.json());
      const sel = $("ssid-select");
      sel.innerHTML = '<option value="">— select —</option>';
      list.forEach((ap) => {
        const o = document.createElement("option");
        o.value = ap.ssid;
        o.textContent = ap.ssid + " (" + ap.rssi + " dBm)";
        sel.appendChild(o);
      });
      $("wifi-status-line").textContent = "Found " + list.length + " network(s)";
    } catch (e) {
      $("wifi-status-line").textContent = "Scan failed";
    }
    $("btn-scan").disabled = false;
  });

  $("btn-wifi-connect").addEventListener("click", async () => {
    const ssid = $("ssid-manual").value.trim() || $("ssid-select").value;
    const password = $("wifi-pass").value;
    if (!ssid) {
      $("wifi-status-line").textContent = "SSID required";
      return;
    }
    $("btn-wifi-connect").disabled = true;
    try {
      await fetch("/api/wifi/connect", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ ssid, password }),
      });
      const ok = await validateWifiConnection();
      if (ok) {
        await fetch("/api/wifi/complete", { method: "POST" });
        wifiComplete = true;
        unlocked.xyte = true;
        refreshTabLocks();
        showTab("xyte");
        $("wifi-status-line").textContent = "Wi‑Fi complete — Xyte tab unlocked";
      }
    } catch (e) {
      $("wifi-status-line").textContent = "Connect request failed";
    }
    $("btn-wifi-connect").disabled = false;
  });

  /* ---- Xyte tab ---- */
  function chip(label, cls) {
    const s = document.createElement("span");
    s.className = "chip " + (cls || "");
    s.textContent = label;
    return s;
  }

  async function refreshStatus() {
    try {
      const st = await fetch("/api/status").then((r) => r.json());
      if (st.wifi && st.wifi.has_ip) {
        wifiComplete = true;
        unlocked.xyte = true;
      }
      if (st.xyte && st.xyte.registered) {
        xyteComplete = true;
        unlocked.gpio = true;
      }
      if (st.onboard_phase >= 1) unlocked.xyte = true;
      if (st.onboard_phase >= 2) unlocked.gpio = true;
      refreshTabLocks();

      if (active === "xyte" || true) {
        const box = $("xyte-chips");
        if (box) {
          box.innerHTML = "";
          box.appendChild(chip("STA " + (st.wifi.has_ip ? "up" : "down"), st.wifi.has_ip ? "ok" : "bad"));
          box.appendChild(chip("Wi‑Fi " + st.wifi.state, st.wifi.has_ip ? "ok" : "warn"));
          box.appendChild(chip(st.xyte.registered ? "Registered" : "Not registered", st.xyte.registered ? "ok" : "warn"));
          box.appendChild(chip("HTTP " + (st.xyte.last_http || "—"), st.xyte.last_ok ? "ok" : "warn"));
          box.appendChild(chip(st.xyte.last_status || "idle", st.xyte.last_ok ? "ok" : ""));
          box.appendChild(chip(st.agent_running ? "Agent on" : "Agent off", st.agent_running ? "ok" : "warn"));
        }
      }
    } catch (e) {
      /* ignore poll errors during SoftAP transitions */
    }
  }

  async function loadXyteForm() {
    const c = await fetch("/api/xyte/config").then((r) => r.json());
    $("hw-key").value = c.hardware_key || "";
    $("sn").value = c.sn || "";
    $("cloud-id").value = c.cloud_id || "";
    $("telem-iv").value = c.telemetry_interval_sec || 15;
    $("device-id").value = c.device_id || "";
    $("hub-url").value = c.hub_url || "";
  }

  $("btn-xyte-save").addEventListener("click", async () => {
    await fetch("/api/xyte/config", {
      method: "PUT",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        hardware_key: $("hw-key").value.trim(),
        sn: $("sn").value.trim(),
        telemetry_interval_sec: Number($("telem-iv").value) || 15,
      }),
    });
    $("xyte-msg").textContent = "Saved";
    loadXyteForm();
  });

  $("btn-xyte-register").addEventListener("click", async () => {
    await fetch("/api/xyte/config", {
      method: "PUT",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        hardware_key: $("hw-key").value.trim(),
        sn: $("sn").value.trim(),
        telemetry_interval_sec: Number($("telem-iv").value) || 15,
      }),
    });
    $("xyte-msg").textContent = "Registering…";
    const r = await fetch("/api/xyte/register", { method: "POST" }).then((res) => res.json());
    $("xyte-msg").textContent = r.ok ? "Registered OK" : "Register failed: " + (r.message || r.http);
    await loadXyteForm();
    await refreshStatus();
    if (r.ok) {
      xyteComplete = true;
      unlocked.gpio = true;
      refreshTabLocks();
      showTab("gpio");
    }
  });

  /* ---- GPIO tab ---- */
  function addPinRow(pin) {
    const tb = $("pin-table").querySelector("tbody");
    const tr = document.createElement("tr");
    tr.innerHTML =
      '<td><input class="p-name" value="' +
      (pin.name || "") +
      '"/></td>' +
      '<td><input class="p-gpio" type="number" min="0" max="48" value="' +
      (pin.gpio ?? 4) +
      '"/></td>' +
      '<td><select class="p-mode"><option value="input">input</option><option value="output">output</option><option value="adc">adc</option></select></td>' +
      '<td><select class="p-pull"><option value="none">none</option><option value="up">up</option><option value="down">down</option></select></td>' +
      '<td class="p-live">—</td>' +
      '<td><button type="button" class="secondary p-del">×</button> <button type="button" class="secondary p-tog" title="Toggle output">⏻</button></td>';
    tr.querySelector(".p-mode").value = pin.mode || "input";
    tr.querySelector(".p-pull").value = pin.pull || "none";
    tr.querySelector(".p-del").onclick = () => tr.remove();
    tr.querySelector(".p-tog").onclick = async () => {
      const name = tr.querySelector(".p-name").value.trim();
      if (!name) return;
      const live = tr.querySelector(".p-live").textContent;
      const next = live !== "true";
      await fetch("/api/gpio/set", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ name, value: next }),
      });
      pollGpioValues();
    };
    tb.appendChild(tr);
  }

  function collectPins() {
    const pins = [];
    $("pin-table").querySelectorAll("tbody tr").forEach((tr) => {
      const name = tr.querySelector(".p-name").value.trim();
      if (!name) return;
      pins.push({
        name,
        gpio: Number(tr.querySelector(".p-gpio").value),
        mode: tr.querySelector(".p-mode").value,
        pull: tr.querySelector(".p-pull").value,
        invert: false,
      });
    });
    return { telemetry_interval_sec: Number($("telem-iv").value) || 15, pins };
  }

  $("btn-add-pin").addEventListener("click", () => addPinRow({ name: "pin_" + Date.now() % 1000, gpio: 4, mode: "input", pull: "up" }));

  $("btn-gpio-apply").addEventListener("click", async () => {
    const cfg = collectPins();
    const r = await fetch("/api/gpio/config", {
      method: "PUT",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(cfg),
    }).then((res) => res.json());
    $("gpio-msg").textContent = r.ok ? "Pin map applied" : "Apply failed";
  });

  $("btn-lua-run").addEventListener("click", () => {
    $("gpio-msg").textContent = "Lua bridge not enabled in this scaffold build.";
  });

  async function loadGpio() {
    const cfg = await fetch("/api/gpio/config").then((r) => r.json());
    const tb = $("pin-table").querySelector("tbody");
    tb.innerHTML = "";
    (cfg.pins || []).forEach(addPinRow);
    if (!(cfg.pins || []).length) {
      addPinRow({ name: "door_contact", gpio: 4, mode: "input", pull: "up" });
      addPinRow({ name: "relay_1", gpio: 5, mode: "output", pull: "none" });
    }
  }

  async function pollGpioValues() {
    if (active !== "gpio") return;
    try {
      const vals = await fetch("/api/gpio/values").then((r) => r.json());
      $("pin-table").querySelectorAll("tbody tr").forEach((tr) => {
        const name = tr.querySelector(".p-name").value.trim();
        if (name && Object.prototype.hasOwnProperty.call(vals, name)) {
          tr.querySelector(".p-live").textContent = String(vals[name]);
        }
      });
    } catch (e) {
      /* ignore */
    }
  }

  /* boot */
  refreshTabLocks();
  loadXyteForm().catch(() => {});
  loadGpio().catch(() => {});
  refreshStatus();
  setInterval(refreshStatus, 1500);
  setInterval(pollGpioValues, 1000);
})();
