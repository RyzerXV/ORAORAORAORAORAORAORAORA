class_name Ui
extends Control
## All menus and the in-match HUD, drawn directly in a virtual 1920x1080 layout.

const Main := preload("res://scripts/main.gd")
const INK := Color(0.03, 0.03, 0.05)
const GOLD := Color(1, 0.76, 0.3)
const RED := Color(0.9, 0.1, 0.17)
const NEON := Color(0.2, 0.85, 1)
const WHITE := Color(0.97, 0.97, 0.98)
const GREY := Color(0.62, 0.63, 0.7)

const MAIN_ITEMS: Array[String] = ["ARCADE MODE", "VERSUS MODE", "VERSUS CPU", "TRAINING MODE", "SURVIVAL MODE", "CHARACTERS", "SETTINGS", "EXIT GAME"]
const MAIN_HINTS: Array[String] = ["Fight through the roster and face the Null Warden.", "Two players on one machine.", "A single match against the computer.",
	"Practice combos against a configurable dummy.", "One health bar. How many can you beat?", "Study every fighter and move list.", "Difficulty, audio, video and controls.", "Return to desktop."]
const DIFFICULTIES: Array[String] = ["BEGINNER", "EASY", "NORMAL", "HARD", "NIGHTMARE"]
const DUMMIES: Array[String] = ["STAND", "CROUCH", "JUMP", "BLOCK ALL", "CPU"]
const MODES: Array[String] = ["ARCADE", "VERSUS", "VERSUS CPU", "TRAINING", "SURVIVAL"]
const QUALITIES: Array[String] = ["LOW", "MEDIUM", "HIGH"]
const VISIBLE_MOVES := 17
const PORTRAIT_CELL := 160.0
const CELL_GAP := 12.0

enum { LEFT, CENTER, RIGHT }

var game: Main
var bold: Font = load("res://fonts/SairaCondensed-Bold.ttf")
var medium: Font = load("res://fonts/SairaCondensed-Medium.ttf")

var _clock := 0.0
var _delta := 0.0
var _menu := 0
var _pause := 0
var _result := 0
var _setting := 0
var _control_row := 0
var _control_column := 0
var _rebinding := false
var _cursor: Array[int] = [0, 1]
var _locked: Array[bool] = [false, false]
var _gallery := false
var _lock_time := 0.0
var _stage := 0
var _moves_fighter := 0
var _moves_scroll := 0
var _moves_return := 0
var _settings_return := 0
var _trail: Array[float] = [1.0, 1.0]
## Clickable areas of the current frame: { rect, action }.
var _hot: Array[Dictionary] = []
var _origin := Vector2.ZERO


func _init(owner_game: Main) -> void:
	game = owner_game
	set_anchors_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_STOP


func reset_match() -> void:
	_trail = [1.0, 1.0]


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		for item in _hot:
			if item.rect.has_point(event.position - _origin):
				item.action.call()
				return


# ------------------------------------------------------------------ Navigation

func tick(delta: float) -> void:
	_clock += delta
	_delta = delta
	queue_redraw()
	if not game.load_error.is_empty():
		return
	var a := game.controls.consume_menu(0)
	var b := game.controls.consume_menu(1)
	if _rebinding:
		return
	if game.screen == Main.Screen.SELECT and game.mode == Main.Mode.VERSUS and not _gallery:
		_tick_select(a, b)
		return
	if game.screen == Main.Screen.FIGHT and not game.paused:
		if a.pause or b.pause:
			_pause = 0
			game.set_paused(true)
			game.sound.sfx(Fc.Sfx.UI_ACCEPT)
		return
	# Outside of versus selection either player may navigate.
	a.x = a.x if a.x else b.x
	a.y = a.y if a.y else b.y
	a.accept = a.accept or b.accept
	a.back = a.back or b.back
	if a.x or a.y:
		game.sound.sfx(Fc.Sfx.UI_MOVE)
	if a.accept:
		game.sound.sfx(Fc.Sfx.UI_ACCEPT)
	elif a.back:
		game.sound.sfx(Fc.Sfx.UI_BACK)
	match game.screen:
		Main.Screen.MENU:
			_menu = posmod(_menu + a.y, MAIN_ITEMS.size())
			if a.accept:
				_accept_main(_menu)
		Main.Screen.SELECT: _tick_select(a, { x = 0, y = 0, accept = false, back = false })
		Main.Screen.STAGE: _tick_stage(a)
		Main.Screen.FIGHT: _tick_pause(a)
		Main.Screen.RESULTS: _tick_results(a)
		Main.Screen.SETTINGS: _tick_settings(a)
		Main.Screen.CONTROLS: _tick_controls(a)
		Main.Screen.MOVES:
			_moves_scroll = clampi(_moves_scroll + a.y, 0, maxi(0, game.core.fighter_moves(_moves_fighter).size() - VISIBLE_MOVES))
			if a.back or a.accept:
				game.open(_moves_return)


func _open_selection(mode: int) -> void:
	_gallery = mode < 0
	_locked = [false, false]
	_lock_time = 0.0
	game.begin_selection(Main.Mode.TRAINING if _gallery else mode)


func _open_moves(fighter: int, return_to: int) -> void:
	_moves_fighter = fighter
	_moves_scroll = 0
	_moves_return = return_to
	game.open(Main.Screen.MOVES)


func _open_settings(return_to: int) -> void:
	_setting = 0
	_settings_return = return_to
	game.open(Main.Screen.SETTINGS)


func _accept_main(item: int) -> void:
	_menu = item
	match item:
		0: _open_selection(Main.Mode.ARCADE)
		1: _open_selection(Main.Mode.VERSUS)
		2: _open_selection(Main.Mode.VERSUS_CPU)
		3: _open_selection(Main.Mode.TRAINING)
		4: _open_selection(Main.Mode.SURVIVAL)
		5: _open_selection(-1)
		6: _open_settings(Main.Screen.MENU)
		7: get_tree().quit()


func _picks_both() -> bool: # the same player also picks the opponent
	return not _gallery and game.mode in [Main.Mode.VERSUS_CPU, Main.Mode.TRAINING]


func _is_versus() -> bool:
	return game.mode == Main.Mode.VERSUS and not _gallery


func _lock(player: int) -> void:
	_locked[player] = true
	_lock_time = 0.0
	game.sound.voice("name_" + game.info[game.selectable[_cursor[player]]].id)


func _accept_select(player: int) -> void:
	if _gallery:
		_open_moves(game.selectable[_cursor[0]], Main.Screen.SELECT)
	elif not _locked[player]:
		_lock(player)


func _tick_select(a: Dictionary, b: Dictionary) -> void:
	var list := game.selectable
	var columns := ceili(list.size() / 2.0)
	var move := func(player: int, input: Dictionary) -> void:
		if not _locked[player] and (input.x or input.y):
			_cursor[player] = posmod(_cursor[player] + input.x + input.y * columns, list.size())
	if _is_versus():
		var inputs := [a, b]
		for i in 2:
			move.call(i, inputs[i])
			if inputs[i].accept and not _locked[i]:
				_lock(i)
			elif inputs[i].back:
				if i == 0 and not _locked[0]:
					game.go_to_menu()
					return
				_locked[i] = false
	else:
		var active := 1 if _picks_both() and _locked[0] else 0
		move.call(active, a)
		if a.back:
			if not _locked[0]:
				_gallery = false
				game.go_to_menu()
				return
			if _locked[1]:
				_locked[1] = false
			else:
				_locked[0] = false
		elif a.accept:
			_accept_select(active)
			if game.screen != Main.Screen.SELECT:
				return
	var both := _is_versus() or _picks_both()
	var second := _is_versus() or (_picks_both() and _locked[0])
	game.showcase(list[_cursor[0]], list[_cursor[1]] if second else -1, _locked[0], _locked[1])
	if _locked[0] and (not both or _locked[1]):
		_lock_time += _delta
		if _lock_time < 1.1:
			return # let the victory pose play
		if both:
			_stage = game.arena.index
			game.open(Main.Screen.STAGE)
		else:
			game.confirm_selection(list[_cursor[0]], list[_cursor[1]], 0)


func _tick_stage(a: Dictionary) -> void:
	if a.x or a.y:
		_change_stage(a.x if a.x else a.y)
	if a.accept:
		_accept_stage()
	elif a.back:
		_locked = [false, false]
		game.open(Main.Screen.SELECT)


func _change_stage(direction: int) -> void:
	_stage = posmod(_stage + direction, Fc.NUM_STAGES)
	game.show_stage(_stage)


func _accept_stage() -> void:
	game.confirm_selection(game.selectable[_cursor[0]], game.selectable[_cursor[1]], _stage)


func _pause_items() -> Array[String]:
	var training := game.mode == Main.Mode.TRAINING
	var items: Array[String] = ["RESUME", "MOVE LIST", "SETTINGS", "RESET POSITION" if training else "RESTART", "CHARACTER SELECT", "MAIN MENU"]
	if training:
		items.insert(1, "DUMMY   <  %s  >" % DUMMIES[game.dummy])
		items.insert(2, "HITBOXES   <  %s  >" % ("ON" if game.show_boxes else "OFF"))
	return items


func _tick_pause(a: Dictionary) -> void:
	_pause = posmod(_pause + a.y, _pause_items().size())
	if a.back or a.pause:
		game.set_paused(false)
	elif a.accept or (a.x and game.mode == Main.Mode.TRAINING and _pause in [1, 2]):
		_accept_pause(_pause, a.x if a.x else 1)


func _accept_pause(item: int, direction := 1) -> void:
	_pause = item
	if game.mode == Main.Mode.TRAINING:
		if item == 1:
			game.dummy = posmod(game.dummy + direction, DUMMIES.size()) as Main.Dummy
			return
		if item == 2:
			game.show_boxes = not game.show_boxes
			return
		if item > 2:
			item -= 2
	match item:
		0: game.set_paused(false)
		1: _open_moves(game.chosen[0], Main.Screen.FIGHT)
		2: _open_settings(Main.Screen.FIGHT)
		3:
			if game.mode == Main.Mode.TRAINING:
				game.start_match()
			else:
				game.rematch()
		4: _open_selection(game.mode)
		5: game.go_to_menu()


func _result_items() -> Array[String]:
	var items: Array[String] = []
	if not game.arcade_cleared():
		if game.state.match_winner == 0 and game.mode in [Main.Mode.ARCADE, Main.Mode.SURVIVAL]:
			items.append("NEXT FIGHT")
		else:
			items.append("TRY AGAIN" if game.mode == Main.Mode.SURVIVAL else "REMATCH")
	items.append("CHARACTER SELECT")
	items.append("MAIN MENU")
	return items


func _tick_results(a: Dictionary) -> void:
	if game.screen_time < 1.2: # ignore mashing from the match
		_result = 0
		return
	_result = posmod(_result + a.y, _result_items().size())
	if a.accept:
		_accept_result(_result)


func _accept_result(item: int) -> void:
	match _result_items()[item]:
		"NEXT FIGHT": game.next_fight()
		"MAIN MENU": game.go_to_menu()
		"CHARACTER SELECT": _open_selection(game.mode)
		_: game.rematch()


func _setting_items() -> Array[String]:
	var s := game.controls.settings
	return ["DIFFICULTY   <  %s  >" % DIFFICULTIES[s.difficulty], "MUSIC   <  %d%%  >" % roundi(s.music * 100), "SOUND   <  %d%%  >" % roundi(s.sfx * 100),
		"CAMERA SHAKE   <  %s  >" % ("ON" if s.shake else "OFF"), "QUALITY   <  %s  >" % QUALITIES[s.quality], "DISPLAY   <  %s  >" % ("FULLSCREEN" if s.fullscreen else "WINDOWED"),
		"VERSUS: FIRST GAMEPAD   <  PLAYER %d  >" % (2 if s.pad_is_p2 else 1), "CONTROLS", "BACK"]


func _tick_settings(a: Dictionary) -> void:
	_setting = posmod(_setting + a.y, _setting_items().size())
	if a.back:
		game.open(_settings_return)
	elif a.accept or a.x:
		_accept_setting(_setting, a.x, a.accept)


func _accept_setting(item: int, direction := 1, accept := true) -> void:
	_setting = item
	var s := game.controls.settings
	var by := direction if direction else 1
	match item:
		0: s.difficulty = posmod(s.difficulty + by, DIFFICULTIES.size())
		1: s.music = clampf(snappedf(s.music + 0.1 * by, 0.1), 0.0, 1.0)
		2: s.sfx = clampf(snappedf(s.sfx + 0.1 * by, 0.1), 0.0, 1.0)
		3: s.shake = not s.shake
		4: s.quality = posmod(s.quality + by, QUALITIES.size())
		5: s.fullscreen = not s.fullscreen
		6: s.pad_is_p2 = not s.pad_is_p2
		7, 8:
			if accept:
				if item == 7:
					_control_row = 0
					_control_column = 0
					game.open(Main.Screen.CONTROLS)
				else:
					game.open(_settings_return)
			return
	game.apply_settings()


func _tick_controls(a: Dictionary) -> void:
	_control_row = posmod(_control_row + a.y, Fc.NUM_ACTIONS + 2)
	_control_column = posmod(_control_column + a.x, 3)
	if a.back:
		game.open(Main.Screen.SETTINGS)
	elif a.accept:
		_accept_control(_control_row, _control_column)


func _accept_control(row: int, column: int) -> void:
	_control_row = row
	_control_column = column
	if row == Fc.NUM_ACTIONS:
		game.controls.reset_bindings()
		game.apply_settings()
	elif row == Fc.NUM_ACTIONS + 1:
		game.open(Main.Screen.SETTINGS)
	else:
		_rebinding = true
		game.controls.capture = _on_captured


func _on_captured(code: int, from_pad: bool) -> void:
	var wants_pad := _control_column == 1
	if from_pad != wants_pad and not (wants_pad and code == KEY_ESCAPE):
		return
	if from_pad == wants_pad:
		game.controls.rebind(_control_column, _control_row, code)
		game.apply_settings()
	game.controls.capture = Callable()
	game.controls.clear()
	_rebinding = false
	game.sound.sfx(Fc.Sfx.UI_ACCEPT)


# ------------------------------------------------------------------ Drawing helpers

func _quad(x: float, y: float, w: float, h: float, color: Color, slant := 0.0) -> void:
	if w <= 0.5 or h <= 0.5 or color.a <= 0.0:
		return
	draw_primitive(PackedVector2Array([Vector2(x + slant, y), Vector2(x + w + slant, y), Vector2(x + w, y + h), Vector2(x, y + h)]), PackedColorArray([color, color, color, color]), PackedVector2Array())


func _text(text: String, x: float, y: float, px: float, color: Color, align := LEFT, heavy := true, shadow := true) -> void:
	if text.is_empty() or color.a <= 0.01:
		return
	var font := bold if heavy else medium
	var points := maxi(int(px), 6)
	if align != LEFT:
		var width := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, points).x
		x -= width * 0.5 if align == CENTER else width
	# y is the top of a line whose height is about 1.2 px
	var at := Vector2(x, y + px * 1.02)
	if shadow:
		var drop := maxf(1.0, px * 0.05)
		draw_string(font, at + Vector2(drop, drop), text, HORIZONTAL_ALIGNMENT_LEFT, -1, points, Color(0, 0, 0, color.a * 0.8))
	draw_string(font, at, text, HORIZONTAL_ALIGNMENT_LEFT, -1, points, color)


func _fade(color: Color, alpha: float) -> Color:
	return Color(color, color.a * alpha)


func _click(x: float, y: float, w: float, h: float, action: Callable) -> void:
	_hot.append({ rect = Rect2(x, y, w, h), action = action })


func _portrait(fighter: int, x: float, y: float, side: float, flip: bool) -> void:
	for poly: Array in game.info[fighter].portrait:
		var points := PackedVector2Array()
		for p: Vector2 in poly[0]:
			points.append(Vector2(x + (1.0 - p.x if flip else p.x) * side, y + p.y * side))
		# A fan: the outlines are convex but may contain repeated points.
		var color: Color = poly[1]
		var colors := PackedColorArray([color, color, color])
		for i in range(1, points.size() - 1):
			draw_primitive(PackedVector2Array([points[0], points[i], points[i + 1]]), colors, PackedVector2Array())


func _panel(x: float, y: float, w: float, h: float, opacity: float) -> void:
	_quad(x, y, w, h, _fade(INK, opacity))
	_quad(x, y, w, 4, RED)
	_quad(x, y + h - 2, w, 2, _fade(GOLD, 0.6))


func _list(items: Array[String], selected: int, x: float, y: float, spacing: float, px: float, action: Callable) -> void:
	for i in items.size():
		var row := y + i * spacing
		if i == selected:
			_quad(x - 26, row - 6, 620, spacing - 8, _fade(RED, 0.72 + 0.13 * sin(_clock * 6.0)), 22)
			_quad(x - 40, row - 6, 8, spacing - 8, GOLD, 22)
		_text(items[i], x + (18 if i == selected else 0), row, px, WHITE if i == selected else GREY)
		_click(x - 40, row - 6, 640, spacing - 4, action.bind(i))


func _footer(hint: String) -> void:
	_quad(-2000, 1030, 6000, 1000, _fade(INK, 0.85))
	_text(hint, 960, 1038, 24, GREY, CENTER, false)


func _header(title: String) -> void:
	_quad(-2000, -1000, 6000, 1108, _fade(INK, 0.85))
	_quad(-2000, 108, 6000, 4, RED)
	_text(title, 60, 20, 58, WHITE)


# ------------------------------------------------------------------ Screens

func _draw() -> void:
	_origin = ((size - Vector2(1920, 1080)) * 0.5).floor()
	draw_set_transform(_origin)
	_hot.clear()
	if not game.load_error.is_empty():
		_quad(-2000, -1000, 6000, 4000, INK)
		_text("FIGHTER DATA ERROR", 960, 440, 60, RED, CENTER)
		_text(game.load_error, 960, 540, 32, WHITE, CENTER, false)
		return
	match game.screen:
		Main.Screen.MENU: _draw_main()
		Main.Screen.SELECT: _draw_select()
		Main.Screen.STAGE: _draw_stage()
		Main.Screen.LOADING: _draw_loading()
		Main.Screen.FIGHT:
			_draw_combat()
			if game.paused:
				_draw_pause()
		Main.Screen.RESULTS: _draw_results()
		Main.Screen.SETTINGS: _draw_settings()
		Main.Screen.CONTROLS: _draw_controls()
		Main.Screen.MOVES: _draw_moves()
	# Every screen change wipes in from a red-edged black shutter.
	var t := game.screen_time / 0.32
	if t < 1.0 and game.screen != Main.Screen.RESULTS:
		var edge := 3000.0 * t * t
		_quad(-700 + edge, -600, 4200, 2400, INK, 160)
		_quad(-720 + edge, -600, 26, 2400, RED, 160)


func _draw_main() -> void:
	_quad(-2000, -100, 2780, 1280, _fade(INK, 0.86), 190)
	_quad(780, -100, 10, 1280, RED, 190)
	_quad(800, -100, 3, 1280, _fade(NEON, 0.8), 190)
	_text("IRON", 110, 60, 170, WHITE)
	_text("CLASH", 110, 205, 170, RED)
	_quad(116, 396, 500, 6, GOLD, 6)
	_list(MAIN_ITEMS, _menu, 120, 440, 68, 44, _accept_main)
	_text("SURVIVAL RECORD  %d     ARCADE CLEARS  %d" % [game.controls.records.survival, game.controls.records.arcade], 1860, 36, 26, GREY, RIGHT)
	_footer(MAIN_HINTS[_menu])


func _draw_card(fighter: int, player: int, x: float) -> void:
	var d: Dictionary = game.info[fighter]
	var accent := RED if player == 0 else NEON
	_quad(x, 150, 500, 500, _fade(INK, 0.72))
	_quad(x, 150, 6, 500, accent)
	_text(d.name, x + 28, 152, 70, WHITE)
	_text(d.style.to_upper(), x + 30, 238, 28, GOLD)
	var rates := { HEALTH = d.rate_health, POWER = d.rate_power, SPEED = d.rate_speed, REACH = d.rate_reach }
	var y := 292.0
	for label: String in rates:
		_text(label, x + 30, y - 2, 24, GREY)
		for i in 10:
			_quad(x + 190 + i * 28, y + 6, 22, 16, accent if i < roundi(clampf(rates[label], 0.0, 1.0) * 10) else _fade(GREY, 0.25), 5)
		y += 32
	_text("+ " + d.strength, x + 30, 428, 25, Color(0.4, 1, 0.5), LEFT, false)
	_text("- " + d.weakness, x + 30, 461, 25, Color(1, 0.5, 0.45), LEFT, false)
	_text("SPECIAL   " + d.special, x + 30, 506, 27, WHITE)
	_text("ULTIMATE   " + d.ultimate, x + 30, 541, 27, GOLD)
	_text("DIFFICULTY   " + d.difficulty.to_upper(), x + 30, 590, 25, GREY)


func _draw_select() -> void:
	var list := game.selectable
	var second := _is_versus() or (_picks_both() and _locked[0])
	_header("CHARACTERS" if _gallery else "SELECT YOUR FIGHTER" if not second or _is_versus() else "SELECT YOUR OPPONENT")
	_text("GALLERY" if _gallery else MODES[game.mode], 1860, 32, 40, GOLD, RIGHT)
	_draw_card(list[_cursor[0]], 0, 40)
	if second:
		_draw_card(list[_cursor[1]], 1, 1380)
	var columns := ceili(list.size() / 2.0)
	var pitch := PORTRAIT_CELL + CELL_GAP
	var left := 960 - (columns * pitch - CELL_GAP) * 0.5
	for i in list.size():
		var x := left + (i % columns) * pitch
		var y := 672 + (i / columns) * pitch
		for player in 2:
			if _cursor[player] != i or (player == 1 and not second):
				continue
			var pulse := 1.0 if _locked[player] else 0.65 + 0.35 * sin(_clock * 8.0)
			var inset := 3.0 if player == 1 and _cursor[0] == i else 7.0 # both cursors stay visible on one cell
			_quad(x - inset, y - inset, PORTRAIT_CELL + inset * 2, PORTRAIT_CELL + inset * 2, _fade(RED if player == 0 else NEON, pulse))
		_portrait(list[i], x, y, PORTRAIT_CELL, false)
		_quad(x, y + PORTRAIT_CELL - 30, PORTRAIT_CELL, 30, _fade(INK, 0.75))
		_text(game.info[list[i]].name, x + PORTRAIT_CELL / 2, y + PORTRAIT_CELL - 30, 23, WHITE, CENTER)
		_click(x, y, PORTRAIT_CELL, PORTRAIT_CELL, _click_fighter.bind(i))
	_footer("Accept: move list     Back: main menu" if _gallery else "Move: choose     Light Kick / Enter: confirm     Heavy Kick / Esc: back")


## First click selects, second click confirms.
func _click_fighter(index: int) -> void:
	var player := 1 if _locked[0] and (_picks_both() or _is_versus()) else 0
	if _locked[player]:
		return
	if _cursor[player] == index:
		_accept_select(player)
	else:
		_cursor[player] = index


func _draw_stage() -> void:
	_header("SELECT ARENA")
	_quad(-2000, 780, 6000, 250, _fade(INK, 0.7))
	var d := game.core.stage(_stage)
	_text(d.name.to_upper(), 960, 780, 88, WHITE, CENTER)
	_text(d.tagline, 960, 890, 32, GOLD, CENTER, false)
	for i in Fc.NUM_STAGES:
		_quad(960 - Fc.NUM_STAGES * 50 + i * 100, 960, 84, 14, RED if i == _stage else _fade(GREY, 0.4), 8)
		_click(960 - Fc.NUM_STAGES * 50 + i * 100, 940, 100, 54, func() -> void: _change_stage(i - _stage))
	_click(460, 200, 1000, 700, _accept_stage)
	_footer("Left / Right: change arena     Light Kick / Enter: fight     Heavy Kick / Esc: back")


func _draw_loading() -> void:
	var t := clampf(game.screen_time / 0.35, 0.0, 1.0)
	var slide := (1.0 - t * t) * 1100.0
	var a: Dictionary = game.info[game.chosen[0]]
	var b: Dictionary = game.info[game.chosen[1]]
	_quad(-2000, -1000, 6000, 4000, INK)
	_quad(-2000 - slide, 150, 2890, 640, a.primary.darkened(0.45), 120)
	_quad(1010 + slide, 150, 2890, 640, b.primary.darkened(0.45), 120)
	_portrait(game.chosen[0], 260 - slide, 170, 600, false)
	_portrait(game.chosen[1], 1060 + slide, 170, 600, true)
	_text(a.name, 560 - slide, 800, 96, WHITE, CENTER)
	_text(b.name, 1360 + slide, 800, 96, WHITE, CENTER)
	_text("VS", 960, 360, 200, GOLD, CENTER)
	var line: String = game.core.stage(game.arena.index).name.to_upper()
	if game.mode == Main.Mode.ARCADE:
		line += "     FIGHT %d / %d" % [game.arcade_index + 1, game.opponents.size()]
	elif game.mode == Main.Mode.SURVIVAL:
		line += "     OPPONENT %d" % (game.survival_wins + 1)
	_text(line, 960, 58, 44, GOLD, CENTER)
	_quad(460, 960, 1000, 10, _fade(GREY, 0.3))
	_quad(460, 960, 1000 * clampf(game.screen_time / Main.LOADING_TIME, 0.0, 1.0), 10, RED)


func _draw_side(player: int) -> void:
	var s: Dictionary = game.state.players[player]
	var left := player == 0
	var align := LEFT if left else RIGHT
	# Bars are described from the screen edge inwards and mirrored for player 2.
	var bar := func(from: float, width: float, y: float, h: float, color: Color) -> void:
		_quad(from if left else 1920 - from - width, y, width, h, color, 8.0 if left else -8.0)
	var at := func(x: float) -> float: return x if left else 1920 - x

	var health: float = s.health
	if _trail[player] < health:
		_trail[player] = health
	elif game.state.players[1 - player].combo == 0 and not game.paused:
		_trail[player] = maxf(health, _trail[player] - _delta * 0.6)
	const EDGE := 170.0
	const FULL := 660.0
	bar.call(EDGE - 6, FULL + 12, 50, 48, _fade(INK, 0.9))
	bar.call(EDGE, FULL, 56, 36, Color(0.24, 0.07, 0.09))
	bar.call(EDGE, FULL * _trail[player], 56, 36, Color(0.95, 0.93, 0.9, 0.9))
	var color := Color(1, 0.5, 0.15).lerp(Color(0.98, 0.85, 0.3), health)
	if health < 0.2:
		color = RED.lerp(Color(1, 0.6, 0.3), 0.5 + 0.5 * sin(_clock * 10.0))
	bar.call(EDGE, FULL * health, 56, 36, color)
	bar.call(EDGE, FULL * health, 56, 10, Color(1, 1, 1, 0.22))

	_quad(26 if left else 1764, 34, 130, 130, RED if s.rage else GOLD)
	_portrait(s.fighter, 30 if left else 1768, 38, 122, not left)
	_text(game.info[s.fighter].name, at.call(EDGE + 8), 8, 36, WHITE, align)
	_text("CPU" if game.is_cpu(player) else "P1" if left else "P2", at.call(EDGE + FULL - 4), 14, 27, RED if left else NEON, RIGHT if left else LEFT)
	if s.rage:
		_text("RAGE", at.call(EDGE + 330), 10, 32, _fade(RED, 0.7 + 0.3 * sin(_clock * 14.0)), CENTER)
	for i in game.state.rounds_to_win:
		bar.call(EDGE + FULL - 40 - i * 44, 34, 106, 14, GOLD if i < s.rounds else _fade(GREY, 0.35))

	# Energy (five pips) and ultimate meter
	bar.call(EDGE, 300, 106, 14, _fade(INK, 0.85))
	bar.call(EDGE, 300 * s.energy, 106, 14, NEON)
	for i in range(1, 5):
		bar.call(EDGE + 60 * i - 1, 2, 106, 14, INK)
	var full: bool = s.ult >= 1.0
	bar.call(40, 420, 1006, 30, _fade(INK, 0.9))
	bar.call(44, 412 * s.ult, 1010, 22, GOLD.lerp(WHITE, 0.5 + 0.5 * sin(_clock * 9.0)) if full else Color(0.68, 0.38, 0.98))
	_text("ULTIMATE READY" if full else "ULTIMATE", at.call(48), 968, 28, GOLD if full else GREY, align)

	if s.combo_show > 0 and s.last_hits >= 2:
		var alpha := minf(1.0, s.combo_show / 20.0)
		_text(str(s.last_hits), at.call(60), 280, 140, _fade(GOLD, alpha), align)
		_text("HITS", at.call(66), 428, 48, _fade(WHITE, alpha), align)
		_text("%d DAMAGE" % s.last_damage, at.call(66), 484, 36, _fade(Color(1, 0.4, 0.4), alpha), align)


func _draw_banners() -> void:
	for b in game.banners:
		var alpha := clampf((b.life - b.age) / 0.25, 0.0, 1.0)
		var punch := 1.0 + 0.6 * pow(maxf(0.0, 1.0 - b.age / 0.14), 2.0) # slams in oversized
		var px: float = 60 * b.size * punch
		if b.side < 0:
			if b.size > 1.4:
				_quad(-2000, 455 - px * 0.3, 6000, px * 1.65, _fade(INK, 0.45 * alpha))
			_text(b.text, 960, 455 - px * 0.12, px, _fade(b.color, alpha), CENTER)
		else:
			_text(b.text, 170 if b.side == 0 else 1750, 170, px * 0.85, _fade(b.color, alpha), LEFT if b.side == 0 else RIGHT)


func _draw_training() -> void:
	var s: Dictionary = game.state.players[0]
	_panel(1500, 560, 380, 270, 0.7)
	var rows := [["LAST COMBO", "%d hits" % s.last_hits], ["DAMAGE", str(s.last_damage)], ["ADVANTAGE", "%+d f" % game.state.advantage],
		["DISTANCE", "%d cm" % game.state.distance], ["DUMMY", DUMMIES[game.dummy]]]
	for i in rows.size():
		_text(rows[i][0], 1524, 576 + i * 48, 28, GREY)
		_text(rows[i][1], 1856, 576 + i * 48, 28, WHITE, RIGHT)
	# Input display: newest at the bottom, one line per change.
	const LABELS := ["U", "D", "B", "F", "LP", "HP", "LK", "HK", "BLOCK", "GRAB", "SS-IN", "SS-OUT", "DASH", "SP", "ULT"]
	var last := -1
	var line := 0
	for bits in game.core.input_history(0):
		if bits == last or line >= 9:
			continue
		last = bits
		var parts := PackedStringArray()
		for i in LABELS.size():
			if bits & (1 << i):
				parts.append(LABELS[i])
		if not parts.is_empty():
			_text(" + ".join(parts), 40, 900 - line * 38, 30, _fade(WHITE, 1.0 - line * 0.09))
			line += 1


func _draw_combat() -> void:
	var s := game.state
	var intro: bool = s.phase == Fc.Phase.INTRO
	if intro or s.phase == Fc.Phase.WIN_POSE or s.freeze > 0:
		_quad(-2000, -1000, 6000, 1100, INK)
		_quad(-2000, 980, 6000, 1100, INK)
		if intro:
			var d: Dictionary = game.info[game.chosen[0 if s.phase_frame < 85 else 1]]
			_text(d.name, 120, 720, 130, WHITE)
			_text(d.style.to_upper(), 126, 866, 44, GOLD)
			_text(d.bio, 126, 924, 32, WHITE, LEFT, false)
		_draw_banners()
		return
	# Soft shade behind the bars keeps them readable on bright arenas.
	var dark := _fade(INK, 0.6)
	draw_primitive(PackedVector2Array([Vector2(-2000, -600), Vector2(4000, -600), Vector2(4000, 0), Vector2(-2000, 0)]), PackedColorArray([dark, dark, dark, dark]), PackedVector2Array())
	draw_primitive(PackedVector2Array([Vector2(-2000, 0), Vector2(4000, 0), Vector2(4000, 200), Vector2(-2000, 200)]), PackedColorArray([dark, dark, _fade(INK, 0), _fade(INK, 0)]), PackedVector2Array())
	_draw_side(0)
	_draw_side(1)
	_quad(890, 30, 140, 96, _fade(INK, 0.9))
	_quad(890, 30, 140, 4, RED)
	_text("--" if s.infinite else "%02d" % s.seconds, 960, 26, 84, RED if not s.infinite and s.seconds <= 10 else WHITE, CENTER)
	if game.mode == Main.Mode.SURVIVAL:
		_text("WINS %d" % game.survival_wins, 960, 130, 34, GOLD, CENTER)
	if game.mode == Main.Mode.TRAINING:
		_draw_training()
	_draw_banners()


func _draw_pause() -> void:
	_quad(-2000, -1000, 6000, 4000, _fade(INK, 0.6))
	var items := _pause_items()
	_panel(600, 160, 720, 190 + items.size() * 66, 0.92)
	_text("PAUSED", 960, 170, 80, WHITE, CENTER)
	_list(items, _pause, 670, 300, 66, 40, _accept_pause)
	_footer("Light Kick / Enter: select     Left / Right: change     Pause: resume")


func _draw_results() -> void:
	var winner: int = game.state.match_winner
	var local := game.mode == Main.Mode.VERSUS
	var good := winner == 0 or (local and winner < 2)
	_quad(-2000, -100, 2780, 1280, _fade(INK, 0.86), 190)
	_quad(780, -100, 10, 1280, GOLD if good else RED, 190)
	var title := "DRAW" if winner == 2 else "CHAMPION" if game.arcade_cleared() else "VICTORY" if good else "DEFEAT"
	_text(title, 100, 70, 150, WHITE if winner == 2 else GOLD if good else RED)
	if winner < 2:
		var id := game.chosen[winner]
		_portrait(id, 110, 270, 220, false)
		_text(game.info[id].name, 360, 268, 68, WHITE)
		_text("PLAYER %d WINS" % (winner + 1) if local else game.info[id].style.to_upper(), 362, 354, 32, GOLD)
		_text("ROUNDS  %d - %d" % [game.state.players[0].rounds, game.state.players[1].rounds], 362, 400, 32, GREY)
	if game.mode == Main.Mode.SURVIVAL:
		_text("WINS  %d     RECORD  %d" % [game.survival_wins, game.controls.records.survival], 112, 520, 40, WHITE)
	elif game.arcade_cleared():
		_text("The Null Warden has fallen.", 112, 520, 40, WHITE)
	elif game.mode == Main.Mode.ARCADE:
		_text("FIGHT  %d / %d" % [game.arcade_index + 1, game.opponents.size()], 112, 520, 40, WHITE)
	if game.screen_time > 1.2:
		_list(_result_items(), _result, 120, 640, 72, 46, _accept_result)


func _draw_settings() -> void:
	_quad(-2000, -1000, 6000, 4000, _fade(INK, 0.72))
	_text("SETTINGS", 120, 70, 100, WHITE)
	_quad(124, 205, 460, 6, RED, 6)
	_list(_setting_items(), _setting, 140, 260, 76, 44, _accept_setting)
	_footer("Up / Down: choose     Left / Right: change     Heavy Kick / Esc: back")


func _draw_controls() -> void:
	_quad(-2000, -1000, 6000, 4000, _fade(INK, 0.88))
	_text("CONTROLS", 120, 20, 72, WHITE)
	var heads := ["PLAYER 1 KEYBOARD", "GAMEPAD", "PLAYER 2 KEYBOARD"]
	for c in 3:
		_text(heads[c], 740 + c * 400, 68, 30, GOLD, CENTER)
	for r in Fc.NUM_ACTIONS + 2:
		var y := 118.0 + r * 49
		var active := r == _control_row
		var color := WHITE if active else GREY
		if active:
			_quad(100, y - 3, 1640, 44, _fade(RED, 0.35), 10)
		if r >= Fc.NUM_ACTIONS:
			_text("RESET TO DEFAULTS" if r == Fc.NUM_ACTIONS else "BACK", 130, y - 2, 31, color)
			_click(100, y - 3, 1640, 46, _accept_control.bind(r, 0))
			continue
		_text(Controls.NAMES[r], 130, y - 2, 31, color)
		for c in 3:
			var cell := active and c == _control_column
			var waiting := cell and _rebinding
			if cell:
				_quad(560 + c * 400, y - 3, 360, 44, GOLD if waiting else RED, 10)
			_text("PRESS A BUTTON..." if waiting else game.controls.binding_name(c, r), 740 + c * 400, y - 1, 29, INK if waiting else WHITE, CENTER, true, not waiting)
			_click(560 + c * 400, y - 3, 360, 46, _accept_control.bind(r, c))
	_footer("Light Kick / Enter: rebind     The left stick always moves     Sidestep + Down: step towards the camera")


func _draw_moves() -> void:
	var d: Dictionary = game.info[_moves_fighter]
	var moves := game.core.fighter_moves(_moves_fighter)
	_quad(-2000, -1000, 6000, 4000, _fade(INK, 0.88))
	_portrait(_moves_fighter, 60, 30, 130, false)
	_text(d.name, 215, 24, 80, WHITE)
	_text(d.style.to_upper(), 220, 118, 34, GOLD)
	const HEADS := ["COMMAND", "DAMAGE", "STARTUP", "ON BLOCK", "HEIGHT", "ENERGY"]
	const COLUMNS := [640, 1240, 1380, 1530, 1690, 1840]
	const LEVELS := ["HIGH", "MID", "LOW", "THROW"]
	for i in 6:
		_text(HEADS[i], COLUMNS[i], 184, 25, GOLD, LEFT if i == 0 else CENTER)
	for row in mini(VISIBLE_MOVES, moves.size() - _moves_scroll):
		var m: Dictionary = moves[row + _moves_scroll]
		var y := 220.0 + row * 46
		if row & 1:
			_quad(50, y - 2, 1840, 44, Color(1, 1, 1, 0.05))
		_text(m.name, 70, y - 2, 32, GOLD if m.kind == Fc.Kind.ULTIMATE else NEON if m.kind == Fc.Kind.SPECIAL else WHITE)
		_text(m.command, 640, y - 1, 29, WHITE, LEFT, false)
		if m.hits == 0:
			_text("PARRY", 1240, y - 1, 29, NEON, CENTER)
		else:
			_text(str(m.damage), 1240, y - 1, 29, WHITE, CENTER)
			_text(str(m.startup), 1380, y - 1, 29, WHITE, CENTER)
			_text("%+d" % m.on_block if m.has_advantage else "-", 1530, y - 1, 29, Color(1, 0.45, 0.45) if m.has_advantage and m.on_block < -12 else WHITE, CENTER)
			_text(LEVELS[m.level], 1690, y - 1, 29, WHITE, CENTER)
		_text("FULL" if m.kind == Fc.Kind.ULTIMATE else str(m.cost) if m.cost > 0 else "-", 1840, y - 1, 29, NEON, CENTER)
	_footer("Up / Down: scroll     Back: return     Special moves can be cancelled from normal hits")
