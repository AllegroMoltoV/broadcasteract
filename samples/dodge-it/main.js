// SPDX-License-Identifier: GPL-2.0-or-later
"use strict";
const columns = 320, rows = 180;
// Keep the marker at face height. Use the original mask coordinates for the hit test.
const topRow = rows * 0.25, endRow = rows * 0.45;
const cells = columns * (endRow - topRow);
const impact = 60, beat = 15;
let player, phase, score, cursor, elapsed, x, y, direction;

function seek() {
    phase = "seek";
    cursor = Math.floor(Math.random() * cells);
}

function start() {
    player = input("player");
    score = 0;
    seek();
}

function acquire() {
    const b = player.bounds();
    const dx = b.width / columns, dy = b.height / rows;
    for (let i = 0; i < 512; i++) {
        const col = cursor % columns, row = topRow + Math.floor(cursor / columns);
        // 577 is coprime to 11520. Even a single occupied cell will be visited.
        cursor = (cursor + 577) % cells;
        const cy = b.y + (row + 0.5) * dy;
        const solid = c => player.alphaAt(b.x + (c + 0.5) * dx, cy) >= 0.5;
        if (!solid(col)) continue;
        let left = col, right = col;
        while (left > 0 && solid(left - 1)) left--;
        while (right + 1 < columns && solid(right + 1)) right++;
        const inset = Math.min(2, Math.floor((right - left) / 2));
        direction = Math.random() < 0.5 ? 1 : -1;
        x = b.x + ((direction > 0 ? left + inset : right - inset) + 0.5) * dx;
        y = cy;
        phase = "aim";
        elapsed = 0;
        return;
    }
}

function centered(name, cx, cy, w, h = w) {
    draw.image(name + ".png", cx - w/2, cy - h/2, w, h);
}

function aim(elapsed) {
    const pulse = (1 - (elapsed % beat) / beat) ** 2;
    const radius = 110 + 200 * (1 - elapsed / impact) + 18 * pulse;
    if (elapsed >= impact - beat) {
        centered("wave", x, y, 90 + 1020 * ((impact - elapsed) / beat) ** 2);
    }
    centered("sight", x, y, radius);
    centered("point", x, y, 32);
    const arrowX = Math.max(58, Math.min(game.width - 58, x + direction * (radius/2 + 64 + pulse*15)));
    const arrowY = Math.max(45, Math.min(game.height - 45, y));
    centered(direction > 0 ? "right" : "left", arrowX, arrowY, 96, 64);
    for (let i = 0; i < 3; i++) {
        centered(elapsed >= i*beat ? "on" : "off", 110 + i*51, 161, 44, 14);
    }
}

function update(dt) {
    if (phase === "end") { game.end(); return; }
    if (phase === "seek") acquire();
    if (phase === "aim" && elapsed === impact) {
        const hit = player.alphaAt(x, y) >= 0.5;
        phase = hit ? "over" : "clear";
        if (!hit) score++;
        audio.play(hit ? "out.wav" : "clear.wav");
        elapsed = 0;
    }
    viewPhase = phase;
    viewTime = elapsed;
    if (phase === "seek") return;
    if (phase === "aim") {
        if (elapsed % beat === 0 && elapsed <= 2 * beat) audio.play("ping.wav");
        elapsed++;
    } else if (++elapsed === (phase === "over" ? 75 : 30)) {
        if (phase === "over") phase = "end";
        else seek();
    }
}

// The last CLEAR frame still belongs to the previous round.
let viewPhase, viewTime;
function render() {
    const phase = viewPhase, elapsed = viewTime;
    draw.image("hud.png", 42, 38, 420, 108);
    draw.text(String(score).padStart(3, "0"), 319, 58, 46);
    if (phase === "seek") {
        centered("wait", 960, 936, 514, 88);
        return;
    }
    if (phase === "aim") {
        aim(elapsed);
        return;
    }
    const over = phase === "over";
    if (elapsed < 15) centered(over ? "burst" : "wave", x, y, 68 + elapsed*20);
    const w = 560 + Math.min(elapsed, 4)*20;
    centered(over ? "over" : "clear", 960, 865, w, w/4);
}

function stop() { player = null; }
