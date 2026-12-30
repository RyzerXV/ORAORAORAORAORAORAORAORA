extends SceneTree
## Plays through the real game with simulated key presses and checks the flow.
##   godot --path Godot --script res://tests/smoke.gd [-- shots=<folder>] [part=flow|arenas|modes]
## With a folder it also saves screenshots (needs a display).

const Main := preload("res://scripts/main.gd")

var game: Main
var shots := ""
var part := ""
var failures := 0


func _initialize() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("shots="):
			shots = arg.trim_prefix("shots=")
		elif arg.begins_with("part="):
			part = arg.trim_prefix("part=")
	run.call_deferred()


func check(ok: bool, what: String) -> void:
	print("[%s] %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		failures += 1


func frames(count: int) -> void:
	for i in count:
		await process_frame


func seconds(time: float) -> void:
	await create_timer(time).timeout


func key(code: Key, hold := 2) -> void:
	for pressed in [true, false]:
		var event := InputEventKey.new()
		event.physical_keycode = code
		event.keycode = code
		event.pressed = pressed
		Input.parse_input_event(event)
		await frames(hold)


func shot(id: String) -> void:
	if shots.is_empty():
		return
	await RenderingServer.frame_post_draw
	root.get_texture().get_image().save_png(shots.path_join(id + ".png"))


func wait_for(screen: int, limit := 20.0) -> bool:
	var start := Time.get_ticks_msec()
	while game.screen != screen and Time.get_ticks_msec() - start < limit * 1000:
		await process_frame
	return game.screen == screen


## Runs the simulation directly until the match ends, with the AI on both sides.
func fast_match() -> int:
	var steps := 0
	while game.screen == Main.Screen.FIGHT and steps < 60 * 60 * 6:
		game.core.step(game.core.ai_input(0, 3), game.core.ai_input(1, 3))
		game.state = game.core.snapshot()
		for event: Dictionary in game.core.events():
			game._handle_event(event)
		if game.state.phase == Fc.Phase.MATCH_OVER:
			game._finish_match()
		steps += 1
	return steps


func run() -> void:
	seed(7)
	Controls.path = "user://smoke_%s.cfg" % part # never touch the player's own save
	game = load("res://main.tscn").instantiate()
	root.add_child(game)
	await frames(5)
	check(game.load_error.is_empty(), "roster loads %s" % game.load_error)
	check(game.selectable.size() == 8 and game.bosses.size() == 1, "8 fighters and 1 boss")
	check(game.screen == Main.Screen.MENU, "starts in the main menu")
	var silent := game.sound._effects.filter(func(w: AudioStreamWAV) -> bool: return w.data.size() < 2000)
	check(game.sound._effects.size() == Sound.NUM_SFX and silent.is_empty(), "every sound effect was rendered")
	var missing := game.info.filter(func(d: Dictionary) -> bool: return not ResourceLoader.exists("res://audio/name_%s.wav" % d.id))
	check(missing.is_empty(), "every fighter has an announcer clip")
	game.show_stage(1)
	await seconds(1.0)
	await shot("menu")

	if part in ["", "flow"]:
		await test_flow()
	if part in ["", "arenas"]:
		await test_arenas()
	if part in ["", "modes"]:
		await test_modes()
	print("%d failures" % failures)
	quit(1 if failures else 0)


func test_flow() -> void:
	# Versus CPU: pick both fighters and the arena with the keyboard.
	await key(KEY_S)
	await key(KEY_S)
	await key(KEY_ENTER)
	check(game.screen == Main.Screen.SELECT and game.mode == Main.Mode.VERSUS_CPU, "menu opens versus CPU selection")
	await key(KEY_J)
	await key(KEY_D)
	await seconds(0.6)
	await shot("select")
	await key(KEY_J)
	check(await wait_for(Main.Screen.STAGE), "arena selection follows")
	await key(KEY_D)
	await seconds(0.6)
	await shot("stage")
	var picked := game.arena.index
	await key(KEY_ENTER)
	check(game.screen == Main.Screen.LOADING and game.arena.index == picked, "match loads on the chosen arena")
	await seconds(0.8)
	await shot("loading")
	check(await wait_for(Main.Screen.FIGHT), "fight starts")
	await seconds(0.7)
	await shot("intro")
	while game.state.phase != Fc.Phase.FIGHT:
		await process_frame

	# Real-time inputs reach the simulation.
	var x := game.fighters[0].position.x
	var down := InputEventKey.new()
	down.physical_keycode = KEY_D
	down.pressed = true
	Input.parse_input_event(down)
	await seconds(0.4)
	check(game.fighters[0].position.x > x + 0.3, "holding D walks forward")
	var up: InputEventKey = down.duplicate()
	up.pressed = false
	Input.parse_input_event(up)
	await key(KEY_ESCAPE)
	check(game.paused, "Esc pauses")
	await shot("pause")
	await key(KEY_ESCAPE)
	check(not game.paused, "Esc resumes")
	var steps := fast_match()
	check(game.screen == Main.Screen.RESULTS, "match finishes after %d steps, winner %d" % [steps, game.state.match_winner])
	await seconds(1.5)
	await shot("results")


func test_arenas() -> void:
	# Every arena, several fighters, live AI fight for the screenshots.
	for i in Fc.NUM_STAGES:
		game.mode = Main.Mode.VERSUS_CPU
		game.confirm_selection(game.selectable[i], game.bosses[0] if i == 4 else game.selectable[(i + 3) % 8], i)
		game.open(Main.Screen.FIGHT)
		var hit := false
		for n in 60 * 40:
			game.core.step(game.core.ai_input(0, 3), game.core.ai_input(1, 3))
			game.state = game.core.snapshot()
			if n < 400:
				continue
			for event: Dictionary in game.core.events():
				if event.type == Fc.Ev.HEAVY_HIT:
					hit = true
					game._handle_event(event)
			if hit:
				break
		check(hit, "arena %d: a heavy hit lands" % i)
		game.screen_time = 1.0 # past the screen transition
		game._accumulator = -1.0 # hold the simulation for the picture
		await frames(2)
		await shot("arena_%d" % i)
		game._accumulator = 0.0
		await frames(30)
		print("    script time per frame %.2f ms" % (Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0))


func test_modes() -> void:
	# Arcade ladder ends with the boss and records a clear.
	game.mode = Main.Mode.ARCADE
	game.confirm_selection(0, 1, 0)
	check(game.opponents.size() == 8 and game.opponents[7] == game.bosses[0], "arcade ends with the boss")
	game.arcade_index = 7
	game.chosen[1] = game.opponents[7]
	game.start_match()
	game.open(Main.Screen.FIGHT)
	fast_match()
	check(game.screen == Main.Screen.RESULTS, "boss match finishes")

	# Training
	game.mode = Main.Mode.TRAINING
	game.show_boxes = true
	game.confirm_selection(4, 2, 2)
	await seconds(1.0)
	for i in 3:
		await key(KEY_D, 8)
	await key(KEY_K, 4)
	await seconds(0.12)
	await shot("training")
	check(game.screen == Main.Screen.FIGHT and game.state.infinite, "training has no timer")
	game.show_boxes = false

	# Versus: the second keyboard layout drives player 2.
	game.mode = Main.Mode.VERSUS
	game.confirm_selection(3, 6, 1)
	game.open(Main.Screen.FIGHT)
	while game.state.phase != Fc.Phase.FIGHT:
		game._step()
	var x := game.fighters[1].position.x
	var left := InputEventKey.new()
	left.physical_keycode = KEY_LEFT
	left.pressed = true
	Input.parse_input_event(left)
	await seconds(0.4)
	check(game.fighters[1].position.x < x - 0.3 or game.state.distance < 280, "arrow keys move player 2")
	left = left.duplicate()
	left.pressed = false
	Input.parse_input_event(left)

	# Gamepad ownership and rebinding
	var pad := InputEventJoypadButton.new()
	pad.button_index = JOY_BUTTON_X
	pad.pressed = true
	game.controls.versus = false
	game.controls.clear()
	Input.parse_input_event(pad)
	await frames(1)
	game.controls._latched[0] |= 0
	check(game.controls._held[0].size() == 1, "gamepad X reaches player 1")
	game.controls.clear()
	game.controls.rebind(0, Fc.Btn.LP, KEY_K)
	check(game.controls.keyboard1[Fc.Btn.LP] == KEY_K and game.controls.keyboard1[Fc.Btn.HP] == KEY_J, "rebinding swaps keys")
	game.controls.reset_bindings()

	for item in [["settings", Main.Screen.SETTINGS], ["controls", Main.Screen.CONTROLS], ["moves", Main.Screen.MOVES]]:
		game.open(item[1])
		await seconds(0.5)
		await shot(item[0])
