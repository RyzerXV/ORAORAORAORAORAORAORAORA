extends Node
## Game flow: feeds players or the AI into the deterministic core at 60 Hz and forwards the result to
## fighters, camera, effects, sound and UI.

enum Mode { ARCADE, VERSUS, VERSUS_CPU, TRAINING, SURVIVAL }
enum Screen { MENU, SELECT, STAGE, LOADING, FIGHT, RESULTS, SETTINGS, CONTROLS, MOVES }
enum Dummy { STAND, CROUCH, JUMP, BLOCK, CPU }

const DATA := "res://data/"
const GOLD := Color(1, 0.72, 0.18)
const RED := Color(1, 0.2, 0.2)
const CYAN := Color(0.3, 0.85, 1)
const LOADING_TIME := 2.4

var core := IronCore.new()
var controls := Controls.new()
var sound: Sound
var cam := Cam.new()
var fx := Fx.new()
var ui: Ui
var fighters: Array[Fighter] = []
var arena: Arena

var load_error := ""
var info: Array[Dictionary] = []
var selectable: Array[int] = []
var bosses: Array[int] = []

var mode := Mode.ARCADE
var screen := Screen.MENU
var screen_time := 0.0
var paused := false
var match_active := false
var state := {} # core snapshot after the last step
var banners: Array[Dictionary] = []
var dummy := Dummy.STAND
var show_boxes := false
var chosen: Array[int] = [0, 1]
var opponents: Array[int] = []
var arcade_index := 0
var survival_wins := 0
var survival_health := 100

var _accumulator := 0.0
var _shown: Array[int] = [-1, -1]
var _celebrate: Array[bool] = [false, false]
var _environment := WorldEnvironment.new()
var _boxes: Array[MeshInstance3D] = []
var _clock := 0.0


func _ready() -> void:
	get_viewport().audio_listener_enable_3d = false
	load_error = _load_roster()
	sound = Sound.new(core)
	ui = Ui.new(self)
	add_child(controls)
	add_child(sound)
	add_child(_environment)
	add_child(cam)
	add_child(fx)
	for i in 2:
		var fighter := Fighter.new(core, i)
		add_child(fighter)
		fighters.append(fighter)
	var layer := CanvasLayer.new()
	add_child(layer)
	layer.add_child(ui)
	cam.make_current()
	apply_settings()
	show_stage(0)
	if load_error.is_empty():
		go_to_menu()


func _load_roster() -> String:
	var base := FileAccess.get_file_as_string(DATA + "base.ini")
	var list := FileAccess.get_file_as_string(DATA + "roster.ini")
	if base.is_empty() or list.is_empty():
		return "Missing data/base.ini or data/roster.ini"
	var ids := PackedStringArray()
	var texts := PackedStringArray()
	for line in list.split("\n"):
		var id := line.strip_edges()
		if id.is_empty() or id.begins_with(";"):
			continue
		var text := FileAccess.get_file_as_string(DATA + id + ".ini")
		if text.is_empty():
			return "Missing data/%s.ini" % id
		ids.append(id)
		texts.append(text)
	var error := core.load_roster(base, ids, texts)
	if not error.is_empty():
		return error
	for i in core.fighter_count():
		var item := core.fighter_info(i)
		item.portrait = core.fighter_portrait(i)
		info.append(item)
		if item.boss:
			bosses.append(i)
		else:
			selectable.append(i)
	return "" if selectable.size() >= 2 else "roster.ini needs at least two fighters"


func apply_settings() -> void:
	var s := controls.settings
	sound.set_volumes(s.music, s.sfx)
	cam.shake_enabled = s.shake
	var viewport := get_viewport()
	viewport.msaa_3d = [Viewport.MSAA_DISABLED, Viewport.MSAA_2X, Viewport.MSAA_4X][s.quality]
	viewport.scaling_3d_scale = [0.7, 1.0, 1.0][s.quality]
	RenderingServer.directional_shadow_atlas_set_size([1024, 2048, 4096][s.quality], true)
	if arena:
		_apply_arena_quality()
	var wanted := DisplayServer.WINDOW_MODE_FULLSCREEN if s.fullscreen else DisplayServer.WINDOW_MODE_WINDOWED
	var current := DisplayServer.window_get_mode()
	if (current == DisplayServer.WINDOW_MODE_FULLSCREEN) != s.fullscreen:
		DisplayServer.window_set_mode(wanted)
	controls.store()


func _apply_arena_quality() -> void:
	arena.sun.shadow_enabled = controls.settings.quality > 0
	arena.environment.glow_enabled = controls.settings.quality > 0


# ------------------------------------------------------------------ Flow

func open(to: Screen) -> void:
	screen = to
	screen_time = 0.0


func go_to_menu() -> void:
	_leave_match()
	show_stage(randi() % Fc.NUM_STAGES)
	var first := randi() % selectable.size()
	var second := (first + 1 + randi() % (selectable.size() - 1)) % selectable.size()
	showcase(selectable[first], selectable[second], false, false)
	open(Screen.MENU)


func begin_selection(new_mode: Mode) -> void:
	mode = new_mode
	_leave_match()
	open(Screen.SELECT)


func _leave_match() -> void:
	match_active = false
	paused = false
	controls.versus = false
	banners.clear()
	fx.clear()
	_hide_boxes()
	sound.music(Fc.Track.MENU)
	cam.snap()


func show_stage(index: int) -> void:
	index = posmod(index, Fc.NUM_STAGES)
	if arena and arena.index == index:
		arena.reset_props()
		return
	if arena:
		arena.queue_free()
	arena = Arena.new(core, index)
	add_child(arena)
	_environment.environment = arena.environment
	_apply_arena_quality()


## Puts up to two fighters (-1 = none) on display.
func showcase(fighter0: int, fighter1: int, celebrate0: bool, celebrate1: bool) -> void:
	var wanted := [fighter0, fighter1]
	for i in 2:
		fighters[i].visible = wanted[i] >= 0
		if wanted[i] < 0:
			_shown[i] = -1
			continue
		var mirror := i == 1 and fighter0 == fighter1
		var key: int = wanted[i] + (1000 if mirror else 0)
		if _shown[i] != key:
			_shown[i] = key
			fighters[i].build(wanted[i], mirror)
	_celebrate = [celebrate0, celebrate1]


func confirm_selection(fighter0: int, fighter1: int, stage: int) -> void:
	chosen = [fighter0, fighter1]
	dummy = Dummy.STAND
	if mode == Mode.ARCADE or mode == Mode.SURVIVAL:
		opponents.clear()
		for id in selectable:
			if id != fighter0:
				opponents.append(id)
		opponents.shuffle()
		if mode == Mode.ARCADE:
			opponents.append_array(bosses)
		arcade_index = 0
		survival_wins = 0
		survival_health = 100
		chosen[1] = opponents[0]
		stage = randi() % Fc.NUM_STAGES
	show_stage(stage)
	start_match()


func next_fight() -> void:
	if mode == Mode.ARCADE:
		arcade_index += 1
	var pick := arcade_index if mode == Mode.ARCADE else survival_wins
	chosen[1] = opponents[pick % opponents.size()]
	show_stage(arena.index + 1)
	start_match()


func rematch() -> void:
	if mode == Mode.SURVIVAL:
		confirm_selection(chosen[0], chosen[1], arena.index)
		return
	arena.reset_props()
	start_match()


func start_match() -> void:
	var options := { training = mode == Mode.TRAINING }
	if mode == Mode.SURVIVAL:
		options.rounds_to_win = 1
		options.start_health = survival_health
	core.start_match(chosen[0], chosen[1], options, randi())
	state = core.snapshot()
	# Rebuild both bodies so no pose carries over from the menus.
	_shown = [-1, -1]
	showcase(chosen[0], chosen[1], false, false)
	banners.clear()
	fx.clear()
	_accumulator = 0.0
	match_active = true
	paused = false
	controls.versus = mode == Mode.VERSUS
	controls.clear()
	cam.snap()
	ui.reset_match()
	sound.music(Fc.Track.BOSS if info[chosen[1]].boss else Fc.Track.FIGHT)
	if mode == Mode.TRAINING:
		open(Screen.FIGHT)
	else:
		open(Screen.LOADING) # versus splash; the simulation starts when it ends
		sound.voice("get_ready")


func set_paused(value: bool) -> void:
	paused = value
	controls.clear()


func arcade_cleared() -> bool:
	return mode == Mode.ARCADE and state.match_winner == 0 and arcade_index >= opponents.size() - 1


func is_cpu(player: int) -> bool:
	return player == 1 and mode != Mode.VERSUS and (mode != Mode.TRAINING or dummy == Dummy.CPU)


func ai_level() -> int:
	var level: int = controls.settings.difficulty
	# Arcade and survival ramp up as the player progresses.
	if mode == Mode.ARCADE:
		if arcade_index >= opponents.size() - 1:
			level += 1
		elif arcade_index < 2:
			level -= 1
	elif mode == Mode.SURVIVAL:
		level += survival_wins / 4 - 1
	return clampi(level, 0, 4)


func _finish_match() -> void:
	var won: bool = state.match_winner == 0
	if mode == Mode.SURVIVAL and won:
		survival_wins += 1
		# Limited recovery between fights: a quarter of the bar.
		survival_health = clampi(int(state.players[0].health * 100.0) + 25, 1, 100)
		controls.records.survival = maxi(controls.records.survival, survival_wins)
		controls.store()
	if arcade_cleared():
		controls.records.arcade += 1
		controls.store()
	if state.match_winner == 2:
		sound.voice("draw")
	else:
		sound.voice("victory" if won or mode == Mode.VERSUS else "defeat")
	sound.music(Fc.Track.MENU)
	controls.clear()
	open(Screen.RESULTS)


# ------------------------------------------------------------------ Simulation

func _input_for(player: int) -> int:
	if is_cpu(player):
		return core.ai_input(player, ai_level())
	if player == 0 or mode == Mode.VERSUS:
		return controls.consume_fight(player)
	match dummy:
		Dummy.CROUCH: return 1 << Fc.Btn.DOWN
		Dummy.JUMP: return 1 << Fc.Btn.UP
		Dummy.BLOCK: return core.block_input(player)
	return 0


func _step() -> void:
	var before: int = state.phase
	core.step(_input_for(0), _input_for(1))
	state = core.snapshot()
	for event: Dictionary in core.events():
		_handle_event(event)
	if state.phase == Fc.Phase.MATCH_OVER and before != Fc.Phase.MATCH_OVER:
		_finish_match()


## side: -1 centre, 0/1 under that player's health bar. A new banner replaces the old one on its side.
func banner(text: String, color: Color, life: float, size: float, side := -1) -> void:
	banners = banners.filter(func(b: Dictionary) -> bool: return b.side != side)
	banners.append({ text = text, color = color, life = life, size = size, side = side, age = 0.0 })


func _handle_event(e: Dictionary) -> void:
	var who: int = e.who
	var at: Vector3 = e.position
	var player: Dictionary = state.players[who]
	var direction: Vector3 = player.face
	var color := Fc.ELEMENTS[e.fx]
	match e.type:
		Fc.Ev.MOVE_START:
			if e.kind == Fc.Kind.SPECIAL:
				sound.sfx(Fc.Sfx.SPECIAL)
				fx.burst(at + Vector3(0, 0.9, 0), color, 10, 1.6, 0.05, 0.4, -2.0)
		Fc.Ev.WHOOSH: sound.sfx(Fc.Sfx.WHOOSH, 1.0 if e.value >= 60 else 0.6)
		Fc.Ev.HIT:
			sound.sfx(Fc.Sfx.HIT_LIGHT)
			fx.impact(at, direction, e.fx, false, false)
			fighters[1 - who].flash(color, 0.35)
			cam.shake(0.14)
		Fc.Ev.HEAVY_HIT:
			sound.sfx(Fc.Sfx.HIT_HEAVY)
			fx.impact(at, direction, e.fx, true, false)
			fighters[1 - who].flash(color, 0.65)
			cam.shake(0.5)
			arena.cheer(0.35)
		Fc.Ev.BLOCK:
			sound.sfx(Fc.Sfx.BLOCK)
			fx.impact(at, -direction, e.fx, false, true)
		Fc.Ev.PERFECT_BLOCK:
			sound.sfx(Fc.Sfx.PERFECT_BLOCK)
			fx.impact(at, -direction, e.fx, true, true)
			banner("PERFECT BLOCK", CYAN, 0.8, 0.8, who)
		Fc.Ev.COUNTER:
			sound.voice("counter")
			banner("COUNTER!", RED, 0.9, 1.0, who)
		Fc.Ev.CRITICAL:
			banner("CRITICAL!", GOLD, 0.9, 1.1, who)
			fx.burst(at, Color("ffc21a"), 18, 7.0, 0.05, 0.5, 5.0)
			cam.shake(0.2)
		Fc.Ev.PUNISH: banner("PUNISH", GOLD, 0.8, 0.8, who)
		Fc.Ev.PARRY:
			sound.sfx(Fc.Sfx.PARRY)
			fx.impact(at, direction, e.fx, true, true)
			banner("PARRY!", CYAN, 0.9, 1.0, who)
		Fc.Ev.ARMOR:
			sound.sfx(Fc.Sfx.BLOCK)
			fx.burst(at, Color("ffb02e"), 12, 3.0, 0.05, 0.3, 3.0)
		Fc.Ev.THROW_CONNECT: sound.sfx(Fc.Sfx.THROW)
		Fc.Ev.THROW_ESCAPE:
			sound.sfx(Fc.Sfx.BLOCK)
			banner("ESCAPE", CYAN, 0.8, 0.8, who)
		Fc.Ev.KNOCKDOWN:
			sound.sfx(Fc.Sfx.LAND)
			fx.burst(at + Vector3(0, 0.05, 0), Color("8a8072"), 14, 2.2, 0.09, 0.5, 0.6)
			cam.shake(0.22)
		Fc.Ev.LAND: sound.sfx(Fc.Sfx.LAND, 0.4)
		Fc.Ev.DASH: sound.sfx(Fc.Sfx.WHOOSH, 0.5)
		Fc.Ev.WALL_HIT:
			sound.sfx(Fc.Sfx.HIT_HEAVY)
			cam.shake(0.6)
			banner("WALL HIT", GOLD, 0.8, 0.8, 1 - who)
			if arena.break_props(at, Vector3(at.x, 0, at.z)):
				sound.sfx(Fc.Sfx.SMASH)
		Fc.Ev.PROJECTILE:
			sound.sfx(Fc.Sfx.PROJECTILE)
			fx.burst(at, color, 10, 2.2, 0.05, 0.25)
		Fc.Ev.PROJECTILE_END: fx.burst(at, color, 14, 3.2, 0.06, 0.3)
		Fc.Ev.ULT_START:
			sound.sfx(Fc.Sfx.ULT_START)
			sound.voice("ultimate")
			banner(e.move.to_upper(), info[player.fighter].glow, 1.3, 1.5)
			fx.burst(at + Vector3.UP, color, 50, 4.2, 0.07, 0.9, -1.5)
			fx.flash(at + Vector3(0, 1.1, 0), color, 7.0, 0.8)
		Fc.Ev.RAGE_START:
			sound.sfx(Fc.Sfx.RAGE)
			banner("RAGE MODE", RED, 1.4, 1.0, who)
			fx.burst(at + Vector3(0, 0.9, 0), Color("ff2020"), 36, 3.8, 0.07, 0.7, -2.0)
		Fc.Ev.ULT_READY:
			if mode != Mode.TRAINING:
				sound.sfx(Fc.Sfx.PERFECT_BLOCK, 0.6)
				banner("ULTIMATE READY", GOLD, 1.0, 0.8, who)
		Fc.Ev.ROUND_CALL:
			if mode == Mode.TRAINING:
				return
			if e.value > 1:
				arena.reset_props()
			sound.sfx(Fc.Sfx.GONG)
			var last: int = state.rounds_to_win - 1
			var deciding: bool = last > 0 and state.players[0].rounds == last and state.players[1].rounds == last
			sound.voice("round_final" if deciding else "round_%d" % clampi(e.value, 1, 3))
			banner("FINAL ROUND" if deciding else "ROUND %d" % e.value, Color.WHITE, 1.6, 1.8)
		Fc.Ev.FIGHT:
			if mode != Mode.TRAINING:
				sound.voice("fight")
				banner("FIGHT!", RED, 0.8, 2.4)
		Fc.Ev.KO:
			sound.sfx(Fc.Sfx.KO)
			sound.voice("ko")
			banner("K.O.", RED, 1.8, 3.0)
			cam.shake(0.8)
			arena.cheer(1.5)
		Fc.Ev.TIME_UP:
			sound.voice("time_up")
			banner("TIME UP", GOLD, 1.8, 2.0)
		Fc.Ev.DRAW:
			sound.voice("draw")
			banner("DRAW", Color.WHITE, 1.8, 2.4)
		Fc.Ev.PERFECT: banner("PERFECT!", GOLD, 2.4, 1.0, who)
		Fc.Ev.ROUND_WON:
			if player.flawless:
				sound.voice("perfect")
			banner(info[player.fighter].name + " WINS", GOLD, 2.2, 1.5)
			arena.cheer(1.0)
		Fc.Ev.NO_ENERGY: banner("NO ENERGY", Color.WHITE, 0.5, 0.6, who)


# ------------------------------------------------------------------ Frame

func _process(delta: float) -> void:
	_clock += delta
	screen_time += delta
	ui.tick(delta)
	if not load_error.is_empty():
		return
	if screen == Screen.LOADING and screen_time > LOADING_TIME:
		open(Screen.FIGHT)
		cam.snap()
	if screen == Screen.FIGHT and not paused:
		const STEP := 1.0 / Fc.FPS
		_accumulator = minf(_accumulator + delta, STEP * 5.0) # never spiral after a hitch
		while _accumulator >= STEP and screen == Screen.FIGHT:
			_accumulator -= STEP
			_step()
		for b in banners:
			b.age += delta
		banners = banners.filter(func(b: Dictionary) -> bool: return b.age < b.life)
	_update_scene(0.0 if paused else delta)


func _update_scene(delta: float) -> void:
	if match_active:
		_update_match_scene(delta)
	else:
		var drift := sin(_clock * 0.35)
		match screen:
			Screen.SELECT, Screen.MOVES:
				# Between the two info cards; alone in the middle while only one is chosen.
				var side := 0.85 if _shown[1] >= 0 else 0.0
				fighters[0].update_showcase(Vector3(-side, 0, 0), 65.0, delta, _celebrate[0])
				fighters[1].update_showcase(Vector3(side, 0, 0), 115.0, delta, _celebrate[1])
				cam.update_menu(Vector3(0, 0.68, 0), 6.4, 0.35, 90.0 + 2.0 * drift, delta)
			Screen.STAGE:
				fighters[0].update_showcase(Vector3(-1.1, 0, 0), 20.0, delta, false)
				fighters[1].update_showcase(Vector3(1.1, 0, 0), 160.0, delta, false)
				cam.update_menu(Vector3(0, 1.3, 0), 9.0, 0.9, 90.0 + 14.0 * drift, delta)
			_:
				# Main menu: both fighters square up on the right-hand side of the screen.
				fighters[0].update_showcase(Vector3(0.7, 0, 0.3), 25.0, delta, false)
				fighters[1].update_showcase(Vector3(1.95, 0, -0.2), 155.0, delta, false)
				cam.update_menu(Vector3(0.2, 1.12, 0), 5.0, 0.14, 84.0 + 5.0 * drift, delta)
	fx.advance(delta, cam.global_position)
	arena.update_occlusion(cam.global_position, cam.focus)


func _update_match_scene(delta: float) -> void:
	var alpha := clampf(_accumulator * Fc.FPS, 0.0, 1.0)
	for i in 2:
		var player: Dictionary = state.players[i]
		var fighter := fighters[i]
		fighter.update_match(player, alpha, delta)
		if delta > 0.0:
			if player.striking:
				fx.trail(i, fighter.strike_point, player.strike_fx, player.strike_kind != Fc.Kind.NORMAL)
			if player.rage and randf() < delta * 40.0:
				fx.burst(fighter.position + Vector3(randf_range(-0.26, 0.26), randf_range(0, 1.2), randf_range(-0.26, 0.26)), Color("ff2a1a"), 1, 0.4, 0.06, 0.6, -2.6)
			fx.projectile(i, player.shot, player.shot_position, player.shot_fx)
	cam.update_match(state, fighters[0].position, fighters[1].position, delta)
	_hide_boxes()
	if show_boxes and mode == Mode.TRAINING:
		_draw_boxes()


func _draw_boxes() -> void:
	const COLORS: Array[Color] = [Color(0.2, 1, 0.3, 0.25), Color(1, 0.9, 0.2, 0.25), Color(1, 0.1, 0.1, 0.5)]
	var list := core.debug_boxes()
	while _boxes.size() < list.size():
		var node := MeshInstance3D.new()
		node.material_override = StandardMaterial3D.new()
		node.material_override.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		node.material_override.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		node.material_override.no_depth_test = true
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(node)
		_boxes.append(node)
	for i in list.size():
		_boxes[i].visible = true
		_boxes[i].mesh = Art.mesh(0 if list[i].kind == 2 else 2)
		_boxes[i].material_override.albedo_color = COLORS[list[i].kind]
		_boxes[i].transform = list[i].transform


func _hide_boxes() -> void:
	for box in _boxes:
		box.visible = false
