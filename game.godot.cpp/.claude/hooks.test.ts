// Claude Code's settings, in the game and at the repository root: an edit in
// the game is formatted, and the end-of-turn check they name is there to run.
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";

const game = join(import.meta.dirname, "..");

for (const [place, start] of [
	["the game", game],
	["the repository root", join(game, "..")],
]) {
	test(`a Claude Code started in ${place} formats an edit in the game`, (t) => {
		const { hooks } = JSON.parse(readFileSync(join(start, ".claude/settings.json"), "utf-8"));
		const sh = (script: string, input = "") =>
			spawnSync("sh", ["-c", script], { env: { ...process.env, CLAUDE_PROJECT_DIR: start }, input }).status;
		mkdirSync(join(game, ".build"), { recursive: true });
		const dir = mkdtempSync(join(game, ".build/hooks-"));
		t.after(() => rmSync(dir, { recursive: true }));
		const file = join(dir, "ugly.py");
		writeFileSync(file, "x=1\n");
		sh(hooks.PostToolUse[0].hooks[0].command, JSON.stringify({ tool_input: { file_path: file } }));
		assert.equal(readFileSync(file, "utf-8"), "x = 1\n");
		assert.equal(sh(`test -x ${hooks.Stop[0].hooks[0].command}`), 0);
	});
}
