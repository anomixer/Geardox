/* Geardox wasm - 3dfx / Glide game catalog (English UI).
 *
 * Data file: 3dfx-games.js (window.VOODOO_DATA).
 * Metadata only: no game images and no 3dfx drivers are bundled here. Selecting
 * a card never changes machine settings; it only calls window.GearCatalog for
 * the import and optional warnings. shell.html implements GearCatalog.
 *
 * Availability is derived from sources/ref so cards stay consistent:
 *   online = freely redistributable demo with a one-click online import
 *   own    = DOS title; bring your own 3dfx build / retail files
 *   ref    = Windows-only 3dfx release, shown only in the reference filter
 */
(function () {
    "use strict";

    var DATA = window.VOODOO_DATA || { games: [], count: 0 };
    var games = DATA.games || [];
    var SOURCES = DATA.sources || {};
    var byId = {};
    games.forEach(function (g) { byId[g.id] = g; });

    var dosCount = games.filter(function (g) { return !g.ref; }).length;
    var refCount = games.length - dosCount;
    var onlineCount = Object.keys(SOURCES).length;

    function esc(s) {
        return String(s == null ? "" : s)
            .replace(/&/g, "&amp;").replace(/</g, "&lt;")
            .replace(/>/g, "&gt;").replace(/"/g, "&quot;");
    }

    function statusOf(g) {
        if (SOURCES[g.id]) return "online";
        return g.ref ? "ref" : "own";
    }

    var BADGE = {
        online: { label: "Online demo", color: "#1b7a6e" },
        own: { label: "Bring your own files", color: "#3f5a8a" },
        ref: { label: "Windows-only reference", color: "#6b6b6b" },
        v2: { label: "Voodoo2", color: "#0d6e8a" },
        v2ready: { label: "V2 driver test", color: "#0d6e8a" }
    };

    function badge(text, color) {
        return '<span style="display:inline-block;font-size:11px;line-height:1.4;padding:3px 7px;' +
            'font-weight:600;background:' + color + ';color:#fff;border-radius:4px;">' + esc(text) + "</span>";
    }

    function badges(g) {
        var out = [badge(BADGE[statusOf(g)].label, BADGE[statusOf(g)].color)];
        if (g.v2) out.push(badge(BADGE.v2.label, BADGE.v2.color));
        if (g.v2ready) out.push(badge(BADGE.v2ready.label, BADGE.v2ready.color));
        return out.join(" ");
    }

    function requirementLine(g) {
        var s = statusOf(g);
        if (s === "online") return "Source: freely redistributable demo, one-click import";
        if (s === "ref") return "Not runnable here: Windows 9x executable, listed for reference only";
        return g.api === "patch"
            ? "Requirement: retail 3dfx SKU or official 3dfx patch"
            : "Requirement: native DOS Glide build";
    }

    var ICON_FOLDER = '<svg width="14" height="14" viewBox="0 0 16 16" fill="currentColor" aria-hidden="true" style="vertical-align:-2px;margin-right:5px;">' +
        '<path d="M1.5 3.2c0-.66.54-1.2 1.2-1.2h3.1l1.6 1.6h6.1c.66 0 1.2.54 1.2 1.2v8.1c0 .66-.54 1.2-1.2 1.2H2.7c-.66 0-1.2-.54-1.2-1.2V3.2Z"/></svg>';
    var ICON_GLOBE = '<svg width="14" height="14" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.3" aria-hidden="true" style="vertical-align:-2px;margin-right:5px;">' +
        '<circle cx="8" cy="8" r="6"/><ellipse cx="8" cy="8" rx="2.6" ry="6"/><path d="M2 8h12"/></svg>';

    function card(g) {
        var meta = [];
        if (g.y) meta.push(g.y);
        if (g.dev) meta.push(g.dev);
        if (g.genre) meta.push(g.genre);

        var s = statusOf(g);
        var infoUrl = "https://www.mobygames.com/search/?q=" + encodeURIComponent(g.t);
        return '<div class="cat-card">' +
            '<div class="cat-card-head"><b>' + esc(g.t) + "</b><small>" + esc(meta[0] || "") + "</small></div>" +
            '<div style="margin:6px 0 8px;font-size:10px;">' + badges(g) + "</div>" +
            (meta.length > 1 ? '<div style="font-size:11px;color:var(--cat-muted);margin-bottom:6px;">' +
                esc(meta.slice(1).join(" / ")) + "</div>" : "") +
            '<div style="font-size:11px;color:var(--cat-muted);line-height:1.5;margin-bottom:4px;">' +
                esc(requirementLine(g)) + "</div>" +
            (g.note ? '<div style="font-size:11px;color:var(--cat-muted);line-height:1.5;margin-bottom:4px;">' +
                "Version: " + esc(g.note) + "</div>" : "") +
            (g.exe ? '<div style="font-size:11px;color:var(--cat-muted);line-height:1.5;margin-bottom:4px;">' +
                "Executable: <b>" + esc(g.exe) + "</b></div>" : "") +
            (g.tip ? '<div style="font-size:12px;color:var(--cat-tip);line-height:1.5;">' +
                "How to run: " + esc(g.tip) + "</div>" : "") +
            '<div class="cat-actions">' +
            (s === "ref" ? "" :
                '<button type="button" class="cat-btn" onclick="window.VOODOO_CATALOG.play(\'' + g.id + '\')">' +
                ICON_FOLDER + "Local import</button>") +
            (s === "online" ? '<button type="button" class="cat-btn ok" onclick="window.VOODOO_CATALOG.playRemote(\'' + g.id + '\')" title="' +
                esc(g.t) + '">' + ICON_GLOBE + "Online import</button>" : "") +
            '<a class="cat-btn" href="' + infoUrl + '" target="_blank" rel="noopener">Info</a>' +
            "</div></div>";
    }

    var currentCat = "all";
    var currentSort = "featured";
    var limit = 60;
    var lastFiltered = [];

    function filtered() {
        var input = document.getElementById("voodooSearch");
        var q = (input && input.value ? input.value : "").trim().toLowerCase();
        var list = games.filter(function (g) {
            var s = statusOf(g);
            if (currentCat === "all" && s === "ref") return false;
            if (currentCat === "ref") return s === "ref";
            if (currentCat === "online") return s === "online";
            if (currentCat === "glide") return s === "own" && g.api === "glide";
            if (currentCat === "patch") return s === "own" && g.api === "patch";
            if (currentCat === "v2") return s !== "ref" && (g.v2 || g.v2ready);
            if (currentCat === "v2test") return g.v2ready;
            if (!q) return true;
            return (g.t + " " + (g.note || "") + " " + (g.dev || "") + " " + (g.genre || "") +
                " " + (g.tip || "")).toLowerCase().indexOf(q) >= 0;
        });

        if (currentSort === "title") list.sort(function (a, b) { return a.t.localeCompare(b.t); });
        else if (currentSort === "titleDesc") list.sort(function (a, b) { return b.t.localeCompare(a.t); });
        else if (currentSort === "year" || currentSort === "yearAsc") {
            var dir = currentSort === "year" ? -1 : 1;
            list.sort(function (a, b) {
                var ya = typeof a.y === "number" ? a.y : Infinity;
                var yb = typeof b.y === "number" ? b.y : Infinity;
                if (ya === yb) return a.t.localeCompare(b.t);
                if (ya === Infinity) return 1;
                if (yb === Infinity) return -1;
                return (ya - yb) * dir;
            });
        }
        else list.sort(function (a, b) {
            return (statusOf(b) === "online" ? 1 : 0) - (statusOf(a) === "online" ? 1 : 0) ||
                (b.star || 0) - (a.star || 0) || a.t.localeCompare(b.t);
        });
        return list;
    }

    function render() {
        lastFiltered = filtered();
        var grid = document.getElementById("voodooGrid");
        if (!grid) return;
        var shown = lastFiltered.slice(0, limit);
        grid.innerHTML = shown.map(card).join("");
        var count = document.getElementById("voodooCount");
        if (count) count.textContent =
            "Showing " + shown.length + " / " + lastFiltered.length + " games (" +
            onlineCount + " online demos, " + dosCount + " DOS titles, " + refCount + " Windows-only reference)";
        var more = document.getElementById("voodooMore");
        if (more) more.style.display = shown.length < lastFiltered.length ? "block" : "none";
    }

    function open() {
        var el = document.getElementById("voodooCatalog");
        if (!el) return;
        el.style.display = "block";
        render();
    }

    function close() {
        var el = document.getElementById("voodooCatalog");
        if (el) el.style.display = "none";
    }

    function play(id) {
        var g = byId[id];
        if (!g || g.ref) return;
        close();
        if (window.GearCatalog && window.GearCatalog.voodooProfile)
            window.GearCatalog.voodooProfile(g);
        if (window.GearCatalog && window.GearCatalog.localImport)
            window.GearCatalog.localImport(g);
    }

    function playRemote(id) {
        var g = byId[id];
        var src = SOURCES[id];
        if (!g || !src) return;
        close();
        if (window.GearCatalog && window.GearCatalog.voodooProfile)
            window.GearCatalog.voodooProfile(g);
        if (window.GearCatalog && window.GearCatalog.remoteImport)
            window.GearCatalog.remoteImport(g, src);
    }

    window.VOODOO_CATALOG = {
        open: open, close: close, play: play, playRemote: playRemote, render: render,
        setCat: function (v) { currentCat = v; limit = 60; render(); },
        setSort: function (v) { currentSort = v; limit = 60; render(); },
        more: function () { limit += 60; render(); },
        count: dosCount
    };

    render();
})();
