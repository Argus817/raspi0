async function requestJson(path, options = {}) {
  const response = await fetch(path, {
    headers: { "Content-Type": "application/json" },
    ...options
  });
  const payload = await response.json();
  if (!response.ok) throw new Error(payload.error || `Request failed (${response.status})`);
  return payload;
}

function spellImage(spell) {
  const image = document.createElement("img");
  image.src = `/static/icons/${spell.icon}`;
  image.alt = "";
  return image;
}

async function setupGow3() {
  const statusText = document.getElementById("status-text");
  const currentKey = document.getElementById("current-key");
  const progressText = document.getElementById("progress-text");
  const prompt = document.getElementById("prompt");
  let promptedIndex = null;

  const post = async (path, body = {}) => {
    try {
      await requestJson(path, { method: "POST", body: JSON.stringify(body) });
    } catch (error) {
      statusText.textContent = error.message;
    }
  };

  document.getElementById("play").addEventListener("click", () => {
    promptedIndex = null;
    prompt.hidden = true;
    post("/api/gow3/play", { mode: "automatic" });
  });
  document.getElementById("manual").addEventListener("click", () => {
    promptedIndex = null;
    prompt.hidden = true;
    post("/api/gow3/play", { mode: "manual" });
  });
  document.getElementById("stop").addEventListener("click", () => {
    promptedIndex = null;
    prompt.hidden = true;
    post("/api/gow3/stop");
  });
  prompt.addEventListener("click", () => {
    if (promptedIndex === null) return;
    prompt.disabled = true;
    post("/api/gow3/press", { index: promptedIndex });
  });

  const refresh = async () => {
    try {
      const state = await requestJson("/api/gow3/state");
      statusText.textContent = state.message;
      currentKey.textContent = state.active ? state.key : "-";
      progressText.textContent = `Step: ${state.index} / ${state.total}`;
      promptedIndex = state.active && state.manual ? state.index : null;
      prompt.hidden = promptedIndex === null;
      prompt.disabled = promptedIndex === null;
      if (promptedIndex !== null) prompt.textContent = `Press ${state.key}`;
    } catch (error) {
      statusText.textContent = error.message;
    }
  };
  await refresh();
  window.setInterval(refresh, 500);
}

function buildSpellCell(name, spell, onClick) {
  const cell = document.createElement("div");
  cell.className = `spell-cell spell-type-${spell.type}`;
  cell.tabIndex = 0;
  cell.setAttribute("role", "button");
  cell.append(spellImage(spell));
  const label = document.createElement("span");
  label.className = "spell-label";
  label.textContent = name;
  cell.append(label);
  cell.addEventListener("click", onClick);
  cell.addEventListener("keydown", (event) => {
    if (event.key === "Enter" || event.key === " ") {
      event.preventDefault();
      onClick();
    }
  });
  return cell;
}

async function setupHogwarts() {
  const data = await requestJson("/api/hogwarts-legacy/data");
  const root = document.getElementById("spell-sets");
  for (const [setId, slots] of Object.entries(data.spell_sets)) {
    const section = document.createElement("section");
    section.className = "spell-set";
    const heading = document.createElement("h2");
    heading.textContent = `Set ${setId}`;
    section.append(heading);
    const grid = document.createElement("div");
    grid.className = "spell-grid";
    for (const slot of ["1", "2", "3", "4"]) {
      const name = slots[slot];
      if (!name || !data.all_spells[name]) continue;
      grid.append(buildSpellCell(name, data.all_spells[name], async () => {
        try {
          await requestJson("/api/hogwarts-legacy/cast", {
            method: "POST",
            body: JSON.stringify({ spellset: setId, slot })
          });
        } catch (error) {
          window.alert(error.message);
        }
      }));
    }
    section.append(grid);
    root.append(section);
  }
}

async function setupEditor() {
  const data = await requestJson("/api/hogwarts-legacy/data");
  const layout = data.spell_sets;
  const setIds = ["1", "2", "3", "4"];
  const slots = ["1", "2", "3", "4"];
  let selected = null;
  const setsRoot = document.getElementById("edit-sets");
  const paletteRoot = document.getElementById("palette");
  const selectionStatus = document.getElementById("selection-status");
  const saveStatus = document.getElementById("save-status");

  for (const setId of setIds) layout[setId] ||= {};

  const render = () => {
    setsRoot.replaceChildren();
    paletteRoot.replaceChildren();
    for (const setId of setIds) {
      const section = document.createElement("section");
      section.className = "editor-set";
      const heading = document.createElement("h2");
      heading.textContent = `Set ${setId}`;
      section.append(heading);
      const grid = document.createElement("div");
      grid.className = "spell-grid";
      for (const slot of slots) {
        const cell = document.createElement("div");
        cell.className = "editor-slot";
        const isSelected = selected?.type === "slot" && selected.set === setId && selected.slot === slot;
        if (isSelected) cell.classList.add("selected");
        const spellName = layout[setId][slot];
        if (spellName && data.all_spells[spellName]) {
          cell.classList.add("filled");
          cell.append(spellImage(data.all_spells[spellName]));
          const label = document.createElement("span");
          label.className = "spell-label";
          label.textContent = spellName;
          cell.append(label);
          const remove = document.createElement("button");
          remove.className = "remove-spell";
          remove.type = "button";
          remove.textContent = "×";
          remove.setAttribute("aria-label", `Remove ${spellName}`);
          remove.addEventListener("click", (event) => {
            event.stopPropagation();
            delete layout[setId][slot];
            selected = null;
            render();
          });
          cell.append(remove);
        }
        cell.addEventListener("click", () => {
          if (!selected) {
            if (layout[setId][slot]) selected = { type: "slot", set: setId, slot };
          } else if (selected.type === "palette") {
            layout[setId][slot] = selected.spell;
            selected = null;
          } else if (selected.set === setId && selected.slot === slot) {
            delete layout[setId][slot];
            selected = null;
          } else {
            const movingSpell = layout[selected.set][selected.slot];
            const previous = layout[setId][slot];
            if (previous) layout[selected.set][selected.slot] = previous;
            else delete layout[selected.set][selected.slot];
            layout[setId][slot] = movingSpell;
            selected = null;
          }
          render();
        });
        grid.append(cell);
      }
      section.append(grid);
      setsRoot.append(section);
    }

    for (const name of data.spell_order) {
      const spell = data.all_spells[name];
      if (!spell) continue;
      const item = document.createElement("button");
      item.type = "button";
      item.className = "palette-spell";
      if (selected?.type === "palette" && selected.spell === name) item.classList.add("selected");
      item.append(spellImage(spell));
      const label = document.createElement("span");
      label.className = "spell-label";
      label.textContent = name;
      item.append(label);
      item.addEventListener("click", () => {
        selected = { type: "palette", spell: name };
        render();
      });
      paletteRoot.append(item);
    }
    selectionStatus.textContent = selected
      ? `Selected: ${selected.type === "palette" ? selected.spell : layout[selected.set][selected.slot]}`
      : "No selection";
  };

  document.getElementById("clear-selection").addEventListener("click", () => {
    selected = null;
    render();
  });
  document.getElementById("save-layout").addEventListener("click", async () => {
    const compact = {};
    for (const setId of setIds) {
      compact[setId] = {};
      for (const slot of slots) {
        if (layout[setId][slot]) compact[setId][slot] = layout[setId][slot];
      }
    }
    try {
      await requestJson("/api/hogwarts-legacy/save-layout", {
        method: "POST",
        body: JSON.stringify({ ...data, spell_sets: compact })
      });
      window.location.href = "/hogwarts-legacy";
    } catch (error) {
      saveStatus.textContent = error.message;
    }
  });
  render();
}

document.addEventListener("DOMContentLoaded", () => {
  const page = document.body.dataset.page;
  const setup = page === "gow3" ? setupGow3
    : page === "hogwarts" ? setupHogwarts
      : page === "edit" ? setupEditor : null;
  if (setup) setup().catch((error) => {
    const status = document.getElementById("save-status") || document.getElementById("status-text");
    if (status) status.textContent = error.message;
  });
});
