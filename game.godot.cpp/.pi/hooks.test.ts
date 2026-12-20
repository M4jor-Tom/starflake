// pi's adapter runs the shared formatter after a write or an edit, and turns a
// failed end-of-turn check into one continuation per run, also for a pi
// started at the repository root.
import assert from "node:assert/strict";
import { execFile } from "node:child_process";
import { accessSync, constants, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { promisify } from "node:util";
import adapter from "./extensions/hooks.ts";

const game = join(import.meta.dirname, "..");
const root = join(game, "..");

// The adapter's handlers, registered on a pi whose exec is the given one.
function wired(exec: (command: string, args: string[]) => Promise<object>) {
	const handlers: Record<string, (event: object, ctx: object) => unknown> = {};
	adapter({ on: (name: string, handler: never) => (handlers[name] = handler), exec } as never);
	return (name: string, event: object) => handlers[name](event, { cwd: "/work" });
}

test("a write or an edit formats the file it names", async () => {
	const calls: string[][] = [];
	const emit = wired(async (command, args) => {
		calls.push([command, ...args]);
		return { code: 0, stderr: "" };
	});
	await emit("tool_result", { toolName: "bash", input: { command: "ls" }, isError: false });
	await emit("tool_result", { toolName: "write", input: { path: "Sim/hud.cpp" }, isError: true });
	assert.deepEqual(calls, []);
	await emit("tool_result", { toolName: "write", input: { path: "Sim/hud.cpp" }, isError: false });
	await emit("tool_result", { toolName: "edit", input: { path: "/abs/play.cpp" }, isError: false });
	assert.deepEqual(calls, [
		[calls[0][0], "/work/Sim/hud.cpp"],
		[calls[0][0], "/abs/play.cpp"],
	]);
});

test("a failed end-of-turn check sends the agent back once per run", async () => {
	const calls: string[] = [];
	let code = 0;
	const emit = wired(async (command) => {
		calls.push(command);
		return { code, stderr: "just lint failed: boom\n" };
	});
	const earlier = { type: "custom", customType: "earlier" };
	const settle = (outcome = "completed") => emit("agent_before_settle", { entries: [earlier], outcome });
	const failure = { type: "custom_message", customType: "stop-check", content: "just lint failed: boom\n", display: true };
	const sentBack = { entries: [earlier, failure], continue: true };

	assert.equal(await settle("error"), undefined);
	assert.equal(calls.length, 0);
	assert.equal(await settle(), undefined);
	code = 2;
	assert.deepEqual(await settle(), sentBack);
	assert.equal(await settle(), undefined);
	assert.equal(calls.length, 2);
	await emit("agent_settled", {});
	assert.deepEqual(await settle(), sentBack);
	accessSync(calls[0], constants.X_OK);
});

const run = promisify(execFile);

// In the project's ignored build directory: the formatter leaves other places alone.
function scratch(t: { after: (fn: () => void) => void }): string {
	mkdirSync(join(game, ".build"), { recursive: true });
	const dir = mkdtempSync(join(game, ".build/hooks-"));
	t.after(() => rmSync(dir, { recursive: true }));
	return dir;
}

test("the formatter it names works from any directory", async (t) => {
	const file = join(scratch(t), "ugly.py");
	writeFileSync(file, "x=1\n");
	process.chdir(tmpdir());
	await wired(run)("tool_result", { toolName: "write", input: { path: file }, isError: false });
	assert.equal(readFileSync(file, "utf-8"), "x = 1\n");
});

test("a file of another kind or outside the project never enters the game shell", async (t) => {
	const dir = scratch(t);
	writeFileSync(join(dir, "nix"), "#!/bin/sh\nexit 97\n", { mode: 0o755 });
	const env = { ...process.env, GODOT_CPP: "", PATH: `${dir}:${process.env.PATH}` };
	const emit = wired((command, args) => run(command, args, { env }));
	await emit("tool_result", { toolName: "write", input: { path: join(dir, "notes.md") }, isError: false });
	await emit("tool_result", { toolName: "write", input: { path: join(root, "ugly.py") }, isError: false });
});

test("a pi started at the repository root loads the same adapter", async () => {
	const entry = await import(join(root, ".pi/extensions/hooks.ts"));
	assert.equal(entry.default, adapter);
});
