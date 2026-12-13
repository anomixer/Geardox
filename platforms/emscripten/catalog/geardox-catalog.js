/* Geardox wasm - MT-32 game catalog (English UI).
 *
 * Data files: mt32-games.js, mt32-sources.js, mt32-descs.js, mt32-hints.js.
 * The catalog only stores metadata; game images are downloaded from the
 * external ZIP library selected in the card, or supplied by the user.
 *
 * This is adapted from DOS Wasm X's catalog for the Geardox browser host.
 * It calls window.GearCatalog, which shell.html implements.
 */
(function () {
    "use strict";

    var DATA = window.MT32_DATA || { games: [], count: 0 };
    var DESCS = window.MT32_DESCS || {};
    var SOURCES = (window.MT32_SOURCES && window.MT32_SOURCES.sources) || {};
    var HINTS = window.MT32_HINTS || {};
    var games = DATA.games || [];
    var byId = {};
    games.forEach(function (g) { byId[g.id] = g; });

    function esc(s) {
        return String(s == null ? "" : s)
            .replace(/&/g, "&amp;").replace(/</g, "&lt;")
            .replace(/>/g, "&gt;").replace(/"/g, "&quot;");
    }

    // A few upstream fields still contain Chinese sentences inside their
    // English data. This build has an English-only UI, so drop those instead
    // of mixing languages inside a card.
    var CJK = /[\u3400-\u9fff\uf900-\ufaff]/;

    function plainEn(text) {
        return text && !CJK.test(text) ? text : "";
    }

    // Featured tips are authored in Chinese in the data file; English wording
    // lives here so the interface never needs the language toggle.
    var TIPS_EN = {
        "the-11th-hour": "First-person FMV adventure; the MT-32 version has a noticeably different atmosphere from the AdLib score.",
        "1830-railroads-robber-barons": "Railroad management sim; some sound effects distort on Old MT-32.",
        "3d-lemmings": "Lemmings with 3D levels; some tracks were not converted for Old MT-32.",
        "the-7th-guest": "Classic FMV puzzle game whose MT-32 score was a major selling point at the time.",
        "aces-of-the-pacific": "WWII Pacific air combat; sound effects sound more normal on New MT-32.",
        "aces-over-europe": "European theater air combat; sound effects sound more normal on New MT-32.",
        "betrayal-at-krondor": "Epic RPG; simultaneous GM/SB output requires a patched version.",
        "conquests-of-the-longbow-the-legend-of-robin-hood": "Sierra classic and a prime example of orchestral MT-32 scoring.",
        "dune-ii-the-building-of-a-dynasty": "The RTS pioneer; Westwood's MT-32 tracks sound excellent.",
        "flashback-1993": "Cinematic platform action with an MT-32 soundtrack.",
        "gabriel-knight-sins-of-the-fathers": "Another Sierra showcase for MT-32 music.",
        "indiana-jones-and-the-fate-of-atlantis": "Classic LucasArts pairing of iMUSE and MT-32.",
        "king-s-quest-iv-the-perils-of-rosella": "Sierra's first game with a complete MT-32 score.",
        "king-s-quest-v-absence-makes-the-heart-go-yonder": "A high point of Sierra adventures, with a complete MT-32 soundtrack.",
        "king-s-quest-vi-heir-today-gone-tomorrow": "Sierra's peak achievement, with a richly layered MT-32 score.",
        "lands-of-lore-the-throne-of-chaos": "Westwood dungeon RPG with an MT-32 soundtrack.",
        "the-legend-of-kyrandia": "Westwood's signature adventure game.",
        "leisure-suit-larry-5-passionate-patti-does-a-little-undercover-work": "Sierra comedy adventure with a jazzy MT-32 score.",
        "maniac-mansion-day-of-the-tentacle": "Dynamic iMUSE music with MT-32 support.",
        "monkey-island-2-lechuck-s-revenge": "The golden combination of iMUSE and MT-32.",
        "police-quest-iii-the-kindred": "Sierra police series with a complete MT-32 soundtrack.",
        "prince-of-persia-1990": "Classic platformer with a surprisingly beautiful MT-32 score.",
        "quest-for-glory-ii-trial-by-fire": "A standout Sierra RPG.",
        "return-to-zork": "FMV adventure with a complete MT-32 soundtrack.",
        "simon-the-sorcerer": "European adventure game with an MT-32 score.",
        "space-quest-iv-roger-wilco-and-the-time-rippers": "A highlight of Sierra's comedic sci-fi series.",
        "star-wars-x-wing": "LucasArts space combat with a complete MT-32 soundtrack.",
        "strike-commander": "Origin's air-combat game with an MT-32 score.",
        "wing-commander": "The start of Origin's space epic, with a classic MT-32 soundtrack.",
        "wing-commander-academy": "MT-32 / LAPC-I or a compatible sound card.",
        "wing-commander-ii-vengeance-of-the-kilrathi": "The MT-32 / CM-32L version had a dedicated soundtrack release.",
        "wing-commander-iii-heart-of-the-tiger": "The FMV Wing Commander still retains an MT-32 audio path.",
        "wing-commander-privateer": "In the installer choose General MIDI then Install Complete; GM tracks are played through the MT-32 synth."
    };

    var GENRE_EN = {
        "冒險": "Adventure", "冒險 / 益智": "Adventure / Puzzle", "益智": "Puzzle",
        "策略": "Strategy", "即時策略": "Real-time strategy", "飛行模擬": "Flight sim",
        "太空模擬": "Space sim", "太空模擬 / 交易": "Space sim / Trading",
        "RPG": "RPG", "RPG / 冒險": "RPG / Adventure", "動作": "Action",
        "動作冒險": "Action adventure"
    };

    var LEVEL_COLOR = {
        ok: { fg: "#3fb950", bg: "rgba(63,185,80,0.12)", label: "Ready to play" },
        manual: { fg: "#d29922", bg: "rgba(210,153,34,0.12)", label: "Needs setup" },
        limited: { fg: "#f85149", bg: "rgba(248,81,73,0.12)", label: "Limited support" }
    };

    function genreOf(g) {
        return g.genre ? (GENRE_EN[g.genre] || g.genre) : "";
    }

    function tipOf(g) {
        var text = TIPS_EN[g.id] || (plainEn(g.tip) ? g.tip : "");
        return text;
    }

    function descOf(g) {
        var d = DESCS[g.id] || {};
        var text = plainEn(d.en);
        if (text) return text;
        if (g.y || g.dev)
            return (g.dev ? g.dev + ", " : "") + (g.y || "") + " DOS game with MT-32 audio support.";
        return "";
    }

    function hintHtml(g) {
        if (!SOURCES[g.id]) return "";
        var h = HINTS[g.id];
        if (!h) return "";
        var c = LEVEL_COLOR[h.level] || LEVEL_COLOR.manual;
        var text = h.en || h.zh || "";
        return '<div style="margin-top:8px;padding:7px 9px;border-radius:6px;' +
            "background:" + c.bg + ";border-left:3px solid " + c.fg + ';">' +
            '<span style="font-size:11px;font-weight:600;color:' + c.fg + ';">MT-32 note &middot; ' + esc(c.label) + "</span>" +
            '<div style="font-size:12px;color:var(--cat-fg);line-height:1.5;margin-top:3px;">' + esc(text) + "</div></div>";
    }

    var BADGE = {
        gm: "#7b3fa1", native: "#1f6f8b", new: "#2b6cb0",
        old: "#6b7280", cm: "#2f855a", intel: "#b7791f", star: "#b8860b"
    };

    function badge(text, color) {
        return '<span style="display:inline-block;font-size:11px;line-height:1.4;padding:3px 7px;' +
            'font-weight:600;background:' + color + ';color:#fff;border-radius:4px;">' + esc(text) + "</span>";
    }

    function badges(g) {
        var out = [];
        if (g.cat === "gm") out.push(badge("GM → MT-32", BADGE.gm));
        else {
            out.push(badge("Native MT-32", BADGE.native));
            if (g.nm) out.push(badge("New", BADGE.new));
            if (g.no) out.push(badge("Old", BADGE.old));
            if (g.cs) out.push(badge("CM-Series", BADGE.cm));
            if (g.im) out.push(badge("Intelligent", BADGE.intel));
        }
        if (g.star) out.push(badge("Featured", BADGE.star));
        return out.join(" ");
    }

    var ICON_FOLDER = '<svg width="14" height="14" viewBox="0 0 16 16" fill="currentColor" aria-hidden="true" style="vertical-align:-2px;margin-right:5px;">' +
        '<path d="M1.5 3.2c0-.66.54-1.2 1.2-1.2h3.1l1.6 1.6h6.1c.66 0 1.2.54 1.2 1.2v8.1c0 .66-.54 1.2-1.2 1.2H2.7c-.66 0-1.2-.54-1.2-1.2V3.2Z"/></svg>';
    var ICON_GLOBE = '<svg width="14" height="14" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.3" aria-hidden="true" style="vertical-align:-2px;margin-right:5px;">' +
        '<circle cx="8" cy="8" r="6"/><ellipse cx="8" cy="8" rx="2.6" ry="6"/><path d="M2 8h12"/></svg>';

    function card(g) {
        var meta = [];
        if (g.y) meta.push(g.y);
        if (g.dev) meta.push(g.dev);
        var genre = genreOf(g);
        if (genre) meta.push(genre);

        var src = SOURCES[g.id];
        var desc = descOf(g);
        var extra = [];
        if (plainEn(g.n)) extra.push('<div style="font-size:11px;color:var(--cat-muted);line-height:1.5;">' + esc(g.n) + "</div>");
        var tip = tipOf(g);
        if (tip) extra.push('<div style="font-size:12px;color:var(--cat-tip);line-height:1.5;">Tip: ' + esc(tip) + "</div>");

        var infoUrl = "https://www.mobygames.com/search/?q=" + encodeURIComponent(g.t);
        return '<div class="cat-card">' +
            '<div class="cat-card-head"><b>' + esc(g.t) + "</b><small>" + esc(meta[0] || "") + "</small></div>" +
            '<div style="margin:6px 0 8px;font-size:10px;">' + badges(g) + "</div>" +
            (meta.length > 1 ? '<div style="font-size:11px;color:var(--cat-muted);margin-bottom:6px;">' +
                esc(meta.slice(1).join(" / ")) + "</div>" : "") +
            (desc ? '<div style="font-size:12px;line-height:1.55;">' + esc(desc) + "</div>" : "") +
            hintHtml(g) +
            (extra.length ? '<details style="margin-top:8px;font-size:11px;"><summary>Compatibility notes</summary>' +
                extra.join("") + "</details>" : "") +
            '<div class="cat-actions">' +
            '<button type="button" class="cat-btn" onclick="window.MT32Catalog.play(\'' + g.id + '\')">' +
            ICON_FOLDER + "Local import</button>" +
            (src ? '<button type="button" class="cat-btn ok" onclick="window.MT32Catalog.playRemote(\'' + g.id + '\')" title="' +
                esc(g.t) + '">' + ICON_GLOBE + "Online import</button>" : "") +
            '<a class="cat-btn" href="' + infoUrl + '" target="_blank" rel="noopener">Info</a>' +
            "</div></div>";
    }

    var currentCat = "all";
    var currentSort = "featured";
    var limit = 60;
    var lastFiltered = [];

    function filtered() {
        var q = (document.getElementById("mt32Search").value || "").trim().toLowerCase();
        var list = games.filter(function (g) {
            if (currentCat === "star" && !g.star) return false;
            if (currentCat === "native" && g.cat !== "native") return false;
            if (currentCat === "gm" && g.cat !== "gm") return false;
            if (currentCat === "new" && !g.nm) return false;
            if (currentCat === "old" && !g.no) return false;
            if (currentCat === "cm" && !g.cs) return false;
            if (currentCat === "intelligent" && !g.im) return false;
            if (!q) return true;
            var d = DESCS[g.id] || {};
            return (g.t + " " + (g.n || "") + " " + (g.dev || "") + " " + (g.genre || "") +
                " " + (d.en || "") + " " + (d.zh || "")).toLowerCase().indexOf(q) >= 0;
        });

        if (currentSort === "title") list.sort(function (a, b) { return a.t.localeCompare(b.t); });
        else if (currentSort === "titleDesc") list.sort(function (a, b) { return b.t.localeCompare(a.t); });
        else if (currentSort === "year" || currentSort === "yearAsc") {
            // Undated entries go last in both directions, never year 0.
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
            return (b.star || 0) - (a.star || 0) || a.t.localeCompare(b.t);
        });
        return list;
    }

    function render() {
        lastFiltered = filtered();
        var grid = document.getElementById("mt32Grid");
        if (!grid) return;
        var shown = lastFiltered.slice(0, limit);
        grid.innerHTML = shown.map(card).join("");
        document.getElementById("mt32Count").textContent =
            "Showing " + shown.length + " / " + lastFiltered.length + " games (" + DATA.count + " total)";
        document.getElementById("mt32More").style.display =
            shown.length < lastFiltered.length ? "block" : "none";
    }

    function open() {
        var el = document.getElementById("mt32Catalog");
        if (!el) return;
        el.style.display = "block";
        render();
    }

    function close() {
        var el = document.getElementById("mt32Catalog");
        if (!el) return;
        el.style.display = "none";
    }

    function announce(g) {
        var banner = document.getElementById("mt32-selected");
        if (!banner) return;
        var text = "Selected: " + g.t + ".";
        var tip = tipOf(g);
        if (tip) text += " " + tip;
        var hint = HINTS[g.id];
        if (hint) text += " MT-32 note: " + (hint.en || hint.zh);
        banner.textContent = text;
        banner.style.display = "block";
    }

    function play(id) {
        var g = byId[id];
        if (!g) return;
        announce(g);
        close();
        if (window.GearCatalog && window.GearCatalog.localImport)
            window.GearCatalog.localImport(g);
    }

    function playRemote(id) {
        var g = byId[id];
        var src = SOURCES[id];
        if (!g || !src) return;
        announce(g);
        close();
        if (window.GearCatalog && window.GearCatalog.remoteImport)
            window.GearCatalog.remoteImport(g, src);
    }

    window.MT32Catalog = {
        open: open, close: close, play: play, playRemote: playRemote, render: render,
        setCat: function (v) { currentCat = v; limit = 60; render(); },
        setSort: function (v) { currentSort = v; limit = 60; render(); },
        more: function () { limit += 60; render(); },
        count: DATA.count, sourceCount: Object.keys(SOURCES).length
    };

    render();
})();
