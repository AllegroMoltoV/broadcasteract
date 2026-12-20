// SPDX-License-Identifier: GPL-2.0-or-later
// Identical inputs and random streams must produce the same game without rendering.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const {join} = require("node:path");
const vm = require("node:vm");

const states = {
    dodge: "[phase, score, cursor, elapsed, x, y, direction]",
    balance: "[phase, score, clock, nextX, stable, touched, flash, head, goal, countdown, missing, age, scale]",
    spin: "s"
};

function replay(name, move, renders) {
    const root = join(__dirname, "../samples", name + "-it");
    const {width, height} = JSON.parse(fs.readFileSync(join(root, "manifest.json"), "utf8"));
    let tick = 0, seed = 17, ended = false;
    let bodies = [], sounds = [], commands = [];
    const math = Object.create(Math);
    math.random = () => (seed = seed * 16807 % 2147483647) / 2147483647;
    const player = {
        bounds: () => ({x: 0, y: 0, width, height}),
        alphaAt(x, y) {
            const cx = move && tick > 24 ? 1090 : 640;
            return Number(((x * 1280 / width - cx) / 120)**2 + ((y * 720 / height - 200) / 145)**2 <= 1);
        }
    };
    const mic = {levels: () => ({available: true, rms: tick < 46 || tick % 80 > 15 ? 0 : .33, peak: .6})};
    // Keep the tray stationary. Inject a spill after the first delivery starts.
    const physics = {
        createWorld() { bodies = []; },
        createBody(o) {
            return bodies.push({vx: 0, vy: 0, angle: 0, angularVelocity: 0, ...o}) - 1;
        },
        state(i) { return bodies[i]; },
        setVelocity(i, vx, vy, angularVelocity = 0) {
            Object.assign(bodies[i], {vx, vy, angularVelocity});
        },
        step() { return []; }
    };
    const ctx = vm.createContext({
        Math: math, physics,
        input: id => ({player, mic})[id],
        game: {width, height, end() { ended = true; }},
        audio: {play(file) { sounds.push(file); }},
        draw: new Proxy({}, {get: (_, method) => (...args) => { commands.push([method, ...args]); }})
    });
    vm.runInContext(fs.readFileSync(join(root, "main.js"), "utf8"), ctx);
    const state = new vm.Script("JSON.stringify(" + states[name] + ")");
    ctx.start();
    return () => {
        tick++;
        sounds = [];
        commands = [];
        if (name === "balance" && tick === 185) bodies.at(-1).y = 120;
        ctx.update(1/30);
        assert.equal(commands.length, 0, name + " drew during update");
        let view;
        for (let i = 0; i < renders && !ended; i++) {
            commands = [];
            ctx.render();
            if (i === 0) view = commands;
            else assert.deepEqual(commands, view, name + " redrew differently at " + tick);
        }
        return {logic: {state: state.runInContext(ctx), seed, sounds, bodies, ended}, view};
    };
}

for (const [name, move] of [["dodge", false], ["dodge", true], ["balance", false], ["spin", false]]) {
    const [skip, once, repeat] = [0, 1, 3].map(n => replay(name, move, n));
    let tick = 0;
    for (;;) {
        assert(++tick <= 720, name + " never ended");
        const label = name + " update " + tick;
        const reference = once(), repeated = repeat();
        assert.deepEqual(skip().logic, reference.logic, label + " without rendering");
        assert.deepEqual(repeated, reference, label + " with three renders");
        if (reference.logic.ended) break;
    }
    console.log(name, move ? "moving" : "stationary", "0/1/3 renders agree through update", tick);
}
