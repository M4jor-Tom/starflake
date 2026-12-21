// Claude Code's settings: an edit in the game is formatted, and the
// end-of-turn check they name is there to run.
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";

const root = join(import.meta.dirname, "..");
const game = join(root, "game.godot.cpp");

test("the after-edit hook formats an edit in the game", (t) => {
	const { hooks } = JSON.parse(readFileSync(join(root, ".claude/settings.json"), "utf-8"));
	const sh = (script: string, input = "") =>
		spawnSync("sh", ["-c", script], { env: { ...process.env, CLAUDE_PROJECT_DIR: root }, input }).status;
	mkdirSync(join(game, ".build"), { recursive: true });
	const dir = mkdtempSync(join(game, ".build/hooks-"));
	t.after(() => rmSync(dir, { recursive: true }));
	const file = join(dir, "ugly.cpp");
	writeFileSync(file, "int  x;\n");
	sh(hooks.PostToolUse[0].hooks[0].command, JSON.stringify({ tool_input: { file_path: file } }));
	assert.equal(readFileSync(file, "utf-8"), "int x;\n");
	assert.equal(sh(`test -x ${hooks.Stop[0].hooks[0].command}`), 0);
});
