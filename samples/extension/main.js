// SPDX-License-Identifier: GPL-2.0-or-later
"use strict";
let request, saveError;
let routes, current, scores, x, tick, points;

function start() {
    routes = [{key: "base", name: "Valley", period: 120, image: "sky.png"}];
    for (const a of game.packages) {
        if (a.id === "base") continue;
        for (const b of a.bundles) {
            const m = b.metadata;
            if (m?.type !== "stage" || typeof m.name !== "string" || !/^[A-Za-z0-9 -]{1,20}$/.test(m.name) ||
                typeof m.recordId !== "string" || !/^[a-z0-9_-]{1,63}$/.test(m.recordId)) continue;
            const key = "extra." + m.recordId;
            if (!routes.some(r => r.key === key))
                routes.push({key, name:m.name, pkg:a.id, bundle:b.id});
        }
    }
    scores = Object.create(null);
    const raw = storage.load();
    if (raw) {
        for (const [key, score] of Object.entries(JSON.parse(raw))) {
            if (Number.isInteger(score) && score > 0 && score <= 100) scores[key] = score;
        }
    }
    current = tick = 0;
    points = null;
}

function update() {
    const event = dock.event();
    if (event && event.id === "next") {
        current = (current + 1) % routes.length;
        request?.release();
        const next = routes[current];
        request = current ? assets.acquire(next.pkg,next.bundle) : null;
        tick = 0;
        points = null;
    }
    const route = routes[current];
    if (request && !tick) {
        const period = request.data?.period;
        if (!request.ready || !Number.isInteger(period) || period<30 || period>600 ||
            !request.files.includes("sky.png")) {
            const message = request.status==="loading" ? "Loading" : "Unavailable: "+(request.error || "route");
            dock.show([{type:"text",label:message},{type:"button",label:"Next route",id:"next"}]);
            return;
        }
        route.image=request.image("sky.png");
        route.period=period;
    }
    if (event && event.id === "mark" && tick > 0) {
        // Score the previous frame, the one the player saw.
        points = Math.round(100 * (1 - Math.abs(x - 320) / 240));
        if (points > (scores[route.key] || 0)) {
            scores[route.key] = points;
            try {
                saveError=storage.save(JSON.stringify(scores)) ? "" : "Unavailable";
            } catch (e) {
                if (!(e instanceof RangeError)) throw e;
                saveError="Record too large";
            }
        }
    }
    x = 320 - 240 * Math.cos(2 * Math.PI * tick++ / route.period);
    const rows = [
        {type:"text", label:route.name + "   " + (current + 1) + " / " + routes.length},
        {type:"button", label:"Mark", id:"mark"}
    ];
    if (routes.length > 1) rows.push({type:"button", label:"Next route", id:"next"});
    rows.push({type:"text", label:"Storage   " + (saveError || storage.status())});
    dock.show(rows);
}

function render() {
    const route = routes[current];
    if (!tick) { draw.image("sky.png",0,0,640,360); return; }
    draw.image(route.image, 0, 0, 640, 360);
    draw.text("SKY PATHS", 40, 24, 30);
    draw.text(route.name, 40, 66, 22);
    draw.text("BEST   " + (scores[route.key] || 0), 458, 30, 20);
    draw.image("dark.png", 60, 140, 520, 80);
    draw.image("light.png", 80, 179, 480, 2);
    draw.image("light.png", 318, 148, 4, 64);
    draw.image("light.png", x - 10, 170, 20, 20);
    draw.text(points === null ? "Press Mark at the center" : "Score   " + points, 68, 240, 24);
}

function stop() {}
