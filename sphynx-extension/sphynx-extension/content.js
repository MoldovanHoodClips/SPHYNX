// Adds the server ID under each server on a Roblox game page. Click it to copy.
const GUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;
const KEYS = ["gameInstanceId", "gameId", "serverId", "id"];

function idIn(object) {
  if (!object || typeof object !== "object") return null;
  for (const key of KEYS) {
    if (typeof object[key] === "string" && GUID.test(object[key])) return object[key];
  }
  return null;
}

// Roblox draws the list with React, which keeps each card's data on the element.
function findServerId(card) {
  const marked = card.querySelector("[data-gameid]");
  if (marked && GUID.test(marked.dataset.gameid)) return marked.dataset.gameid;

  const key = Object.keys(card).find((name) => name.startsWith("__react"));
  let node = key && card[key];
  // Only look a few levels up, so we don't pick up another server's data.
  for (let level = 0; node && level < 4; level++, node = node.return) {
    const props = node.memoizedProps;
    if (!props) continue;
    for (const value of [props, ...Object.values(props)]) {
      const id = idIn(value);
      if (id) return id;
    }
  }
  return null;
}

function addLabels() {
  const place = location.pathname.match(/\/games\/(\d+)/);
  if (!place) return;

  for (const card of document.querySelectorAll(".rbx-public-game-server-item")) {
    const id = findServerId(card);
    if (!id) continue;

    let label = card.querySelector(".sphynx-id");
    if (!label) {
      label = document.createElement("div");
      label.className = "sphynx-id";
      label.style.cssText = "font-size:11px;cursor:pointer;word-break:break-all;margin-top:4px";
      label.title = "Click to copy";
      label.addEventListener("click", () => {
        navigator.clipboard.writeText(label.dataset.copy);
        label.textContent = "Copied!";
      });
      card.appendChild(label);
    }
    // The page reuses cards when the list refreshes, so update old labels.
    if (label.dataset.id !== id) {
      label.dataset.id = id;
      label.dataset.copy = `placeId=${place[1]}&gameInstanceId=${id}`;
      label.textContent = id;
    }
  }
}

setInterval(addLabels, 1000);
