(() => {
  let state = null;
  let selectedTrainId = 1;

  const $ = (id) => document.getElementById(id);

  function showToast(message, type = "success") {
    const container = $("toastContainer");
    const toast = document.createElement("div");
    toast.className = `toast ${type}`;
    toast.textContent = message;
    container.appendChild(toast);
    setTimeout(() => {
      toast.remove();
    }, 4200);
  }

  function escapeHtml(str) {
    return String(str)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  async function fetchState() {
    try {
      const res = await fetch("/api/state");
      if (!res.ok) throw new Error("Failed to load state");
      state = await res.json();
      render();
    } catch (err) {
      showToast("Could not load train state from C backend.", "error");
    }
  }

  function getSelectedTrain() {
    if (!state || !state.trains.length) return null;
    return state.trains.find((t) => t.id === selectedTrainId) || state.trains[0];
  }

  function render() {
    if (!state) return;
    renderTrainTabs();

    const tr = getSelectedTrain();
    if (!tr) return;

    $("kpiAvailable").textContent = `${tr.available_seats} / ${tr.total_seats}`;
    $("kpiCoach").textContent = `Coach ${tr.coach_code}`;
    $("kpiConfirmed").textContent = tr.confirmed_count;
    $("kpiWaitlist").textContent = tr.waitlist_count;
    $("kpiPromotions").textContent = state.stats.total_promotions;

    $("trainTitle").textContent = `${tr.number} ${tr.name} — Coach ${tr.coach_code}`;
    $("trainRoute").textContent = `${tr.route} • Direct-indexed C Seat Array`;

    const submitBtn = $("bookSubmitBtn");
    submitBtn.textContent =
      tr.available_seats > 0
        ? `Book Seat (${tr.available_seats} Available)`
        : `Join Waiting List (Next: WL-${tr.waitlist_count + 1})`;

    renderSeatGrid(tr);
    renderWaitlist(tr);
    renderConfirmedTable(tr);
    renderLogs(state.logs);
  }

  function renderTrainTabs() {
    const container = $("trainTabs");
    container.innerHTML = state.trains
      .map((tr) => {
        const active = tr.id === selectedTrainId ? "active" : "";
        const statusBadge =
          tr.available_seats > 0
            ? `<span class="badge badge-emerald">${tr.available_seats} Free</span>`
            : `<span class="badge badge-amber">WL: ${tr.waitlist_count}</span>`;
        return `
          <button type="button" class="train-tab ${active}" data-train-id="${tr.id}">
            <div class="train-tab-top">
              <span class="train-num">${escapeHtml(tr.number)}</span>
              ${statusBadge}
            </div>
            <div class="train-tab-title">${escapeHtml(tr.name)}</div>
            <div class="train-tab-route">${escapeHtml(tr.route)}</div>
          </button>
        `;
      })
      .join("");

    container.querySelectorAll(".train-tab").forEach((btn) => {
      btn.addEventListener("click", () => {
        selectedTrainId = Number(btn.dataset.trainId);
        render();
      });
    });
  }

  function renderSeatGrid(tr) {
    const grid = $("seatGrid");
    grid.innerHTML = tr.seats
      .map((s) => {
        const cls = s.occupied ? "booked" : "free";
        return `
          <div class="seat-tile ${cls}">
            <div class="seat-top">
              <span>Seat #${s.seat_number}</span>
              <span class="berth-tag">${escapeHtml(s.berth_short)}</span>
            </div>
            <div class="seat-occupant">${s.occupied ? escapeHtml(s.passenger_name) : "Vacant"}</div>
            <div class="seat-pnr">${s.occupied ? `PNR ${s.pnr}` : escapeHtml(s.berth)}</div>
          </div>
        `;
      })
      .join("");
  }

  function renderWaitlist(tr) {
    const track = $("waitlistQueue");
    if (!tr.waitlist.length) {
      track.innerHTML = `<div class="queue-empty">Waiting list FIFO queue is empty for this train.</div>`;
      return;
    }

    track.innerHTML = tr.waitlist
      .map((w, idx) => {
        const isFront = idx === 0;
        const arrow = idx < tr.waitlist.length - 1 ? `<div class="queue-arrow">&rarr;</div>` : "";
        return `
          <div class="queue-node ${isFront ? "front-node" : ""}">
            <div class="queue-node-top">
              <span class="wl-pill">WL-${w.wl_position}${isFront ? " (FRONT)" : ""}</span>
              <button type="button" class="btn btn-danger-sm" data-cancel-pnr="${w.pnr}">Cancel</button>
            </div>
            <strong>${escapeHtml(w.passenger_name)}</strong>
            <span class="seat-pnr">PNR ${w.pnr} • ${w.age}/${escapeHtml(w.gender)}</span>
          </div>
          ${arrow}
        `;
      })
      .join("");

    bindCancelButtons(track);
  }

  function renderConfirmedTable(tr) {
    const tbody = $("confirmedTableBody");
    if (!tr.confirmed.length) {
      tbody.innerHTML = `<tr><td colspan="5" style="text-align:center;color:#64748b;padding:16px;">No confirmed bookings yet.</td></tr>`;
      return;
    }

    tbody.innerHTML = tr.confirmed
      .map(
        (t) => `
          <tr>
            <td class="mono">${t.pnr}</td>
            <td>
              <strong>${escapeHtml(t.passenger_name)}</strong>
              <span style="color:#64748b;font-size:0.78rem;"> (${t.age}, ${escapeHtml(t.gender)})</span>
            </td>
            <td>Seat #${t.seat_number} <span class="berth-tag">${escapeHtml(t.assigned_berth_short)}</span></td>
            <td class="mono" style="font-size:0.78rem;color:#64748b;">${escapeHtml(t.booked_at)}</td>
            <td class="text-right">
              <button type="button" class="btn btn-danger-sm" data-cancel-pnr="${t.pnr}">Cancel</button>
            </td>
          </tr>
        `
      )
      .join("");

    bindCancelButtons(tbody);
  }

  function renderLogs(logs) {
    const list = $("logList");
    if (!logs.length) {
      list.innerHTML = `<li class="log-item">No operations recorded yet.</li>`;
      return;
    }

    const badgeClass = (op) => {
      if (op === "BOOK") return "badge-emerald";
      if (op === "ENQUEUE") return "badge-amber";
      if (op === "PROMOTE") return "badge-indigo";
      if (op === "CANCEL") return "badge-rose";
      return "badge-indigo";
    };

    list.innerHTML = logs
      .map(
        (l) => `
          <li class="log-item">
            <span class="log-time">${escapeHtml(l.timestamp)}</span>
            <span class="badge ${badgeClass(l.operation)}">${escapeHtml(l.operation)}</span>
            <span class="log-msg">${escapeHtml(l.message)}</span>
            <span class="log-comp">${escapeHtml(l.complexity)}</span>
          </li>
        `
      )
      .join("");
  }

  function bindCancelButtons(root) {
    root.querySelectorAll("[data-cancel-pnr]").forEach((btn) => {
      btn.addEventListener("click", () => cancelTicket(Number(btn.dataset.cancelPnr)));
    });
  }

  async function cancelTicket(pnr) {
    try {
      const res = await fetch("/api/cancel", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ pnr }),
      });
      const data = await res.json();
      if (!res.ok || !data.success) {
        showToast(data.error || "Cancellation failed.", "error");
        return;
      }

      if (data.promoted) {
        showToast(
          `Cancelled PNR ${data.cancelled.pnr}. Auto-promoted ${data.promoted.passenger_name} (PNR ${data.promoted.pnr}) from WL-1 to Seat #${data.promoted.seat_number}!`,
          "success"
        );
      } else {
        showToast(`Cancelled PNR ${data.cancelled.pnr} (${data.cancelled.passenger_name}).`, "warn");
      }
      await fetchState();
    } catch (err) {
      showToast("Error communicating with C backend.", "error");
    }
  }

  $("bookForm").addEventListener("submit", async (e) => {
    e.preventDefault();
    const passenger_name = $("passengerName").value.trim();
    const age = Number($("passengerAge").value);
    const gender = $("passengerGender").value;
    const berth_pref = $("berthPref").value;

    if (!passenger_name) return;

    try {
      const res = await fetch("/api/book", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
          train_id: selectedTrainId,
          passenger_name,
          age,
          gender,
          berth_pref,
        }),
      });
      const data = await res.json();
      if (!res.ok || !data.success) {
        showToast(data.error || "Booking failed.", "error");
        return;
      }

      const t = data.ticket;
      if (t.status === "CONFIRMED") {
        showToast(
          `Confirmed! PNR ${t.pnr} assigned Seat #${t.seat_number} (${t.assigned_berth}).`,
          "success"
        );
      } else {
        showToast(
          `Coach full! PNR ${t.pnr} added to Waiting List at WL-${t.wl_position}.`,
          "warn"
        );
      }

      $("passengerName").value = "";
      await fetchState();
    } catch (err) {
      showToast("Booking request failed.", "error");
    }
  });

  $("pnrSearchForm").addEventListener("submit", async (e) => {
    e.preventDefault();
    const pnr = Number($("pnrInput").value);
    if (!pnr) return;

    try {
      const res = await fetch(`/api/pnr?pnr=${encodeURIComponent(pnr)}`);
      const data = await res.json();
      const body = $("pnrModalBody");
      if (!res.ok || !data.found) {
        body.innerHTML = `<p style="color:#e11d48;font-weight:600;">PNR ${pnr} was not found in the hash table.</p>`;
      } else {
        const t = data.ticket;
        const badgeCls =
          t.status === "CONFIRMED"
            ? "badge-emerald"
            : t.status === "WAITLISTED"
            ? "badge-amber"
            : "badge-rose";
        const allocation =
          t.status === "CONFIRMED"
            ? `Seat #${t.seat_number} (${escapeHtml(t.assigned_berth)})`
            : t.status === "WAITLISTED"
            ? `WL-${t.wl_position}`
            : "Released";
        body.innerHTML = `
          <div class="detail-row"><span>PNR Number</span><strong class="mono">${t.pnr}</strong></div>
          <div class="detail-row"><span>Status</span><span class="badge ${badgeCls}">${escapeHtml(t.status)}</span></div>
          <div class="detail-row"><span>Passenger</span><strong>${escapeHtml(t.passenger_name)} (${t.age}/${escapeHtml(t.gender)})</strong></div>
          <div class="detail-row"><span>Train</span><span>${escapeHtml(t.train_number)} ${escapeHtml(t.train_name)}</span></div>
          <div class="detail-row"><span>Coach / Allocation</span><strong>${escapeHtml(t.coach)} • ${allocation}</strong></div>
          <div class="detail-row"><span>Booked At</span><span class="mono">${escapeHtml(t.booked_at)}</span></div>
        `;
      }
      $("pnrModal").classList.remove("hidden");
    } catch (err) {
      showToast("PNR lookup failed.", "error");
    }
  });

  $("closePnrModal").addEventListener("click", () => $("pnrModal").classList.add("hidden"));
  $("pnrModal").addEventListener("click", (e) => {
    if (e.target === $("pnrModal")) $("pnrModal").classList.add("hidden");
  });

  $("resetBtn").addEventListener("click", async () => {
    try {
      await fetch("/api/reset", { method: "POST" });
      showToast("Simulation reset to initial demo state.", "success");
      await fetchState();
    } catch (err) {
      showToast("Reset failed.", "error");
    }
  });

  fetchState();
})();
