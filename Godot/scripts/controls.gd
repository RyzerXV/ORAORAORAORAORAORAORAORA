class_name Controls
extends Node
## Key bindings, saved settings, and translation of keyboards and gamepads into button bits per player.

static var path := "user://iron_clash.cfg"
const NAMES := ["Jump / Up", "Crouch / Down", "Left", "Right", "Light Punch", "Heavy Punch", "Light Kick", "Heavy Kick",
	"Block", "Grab", "Sidestep", "Sidestep (camera)", "Dash", "Special", "Ultimate", "Pause"]
const TRIGGER := 100 # pad codes: button index, or TRIGGER + axis
const PAD_NAMES := { 0: "A", 1: "B", 2: "X", 3: "Y", 4: "BACK", 5: "GUIDE", 6: "START", 7: "L3", 8: "R3", 9: "LB", 10: "RB",
	11: "D-PAD UP", 12: "D-PAD DOWN", 13: "D-PAD LEFT", 14: "D-PAD RIGHT", 104: "LT", 105: "RT" }

var keyboard1: Array
var gamepad: Array
var keyboard2: Array
var settings := { difficulty = 2, music = 0.6, sfx = 0.9, shake = true, quality = 1, fullscreen = false, pad_is_p2 = false }
var records := { survival = 0, arcade = 0 }

var versus := false
## Set by the controls screen; receives the next key (column 0/2) or pad code (column 1).
var capture := Callable()

var _held: Array[Dictionary] = [{}, {}] # source -> action
var _latched: Array[int] = [0, 0]
var _edges: Array[int] = [0, 0]
var _fixed := { accept = false, back = false }


func _init() -> void:
	reset_bindings()
	var file := ConfigFile.new()
	if file.load(path) != OK:
		return
	for key: String in settings:
		var value: Variant = file.get_value("settings", key, settings[key])
		if typeof(value) == typeof(settings[key]):
			settings[key] = value
	settings.difficulty = clampi(settings.difficulty, 0, 4)
	settings.quality = clampi(settings.quality, 0, 2)
	for key: String in records:
		records[key] = int(file.get_value("records", key, 0))
	for key: String in ["keyboard1", "gamepad", "keyboard2"]:
		var list: Variant = file.get_value("bindings", key, null)
		if list is Array and list.size() == Fc.NUM_ACTIONS:
			set(key, list)


func store() -> void:
	var file := ConfigFile.new()
	for key: String in settings:
		file.set_value("settings", key, settings[key])
	for key: String in records:
		file.set_value("records", key, records[key])
	for key: String in ["keyboard1", "gamepad", "keyboard2"]:
		file.set_value("bindings", key, get(key))
	file.save(path)


func reset_bindings() -> void:
	# Order: Fc.Btn. 0 / -1 = unbound. The left stick always moves as well.
	keyboard1 = [KEY_W, KEY_S, KEY_A, KEY_D, KEY_J, KEY_K, KEY_U, KEY_I, KEY_L, KEY_O, KEY_Q, KEY_E, KEY_SPACE, KEY_P, KEY_H, KEY_ESCAPE]
	keyboard2 = [KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_KP_4, KEY_KP_5, KEY_KP_1, KEY_KP_2, KEY_KP_6, KEY_KP_3, KEY_KP_7, KEY_KP_9, KEY_KP_0, KEY_KP_8, KEY_KP_ADD, 0]
	gamepad = [11, 12, 13, 14, 2, 3, 0, 1, 9, 10, 104, -1, 7, 105, 8, 6]


func binding_name(column: int, action: int) -> String:
	if column == 1:
		return PAD_NAMES.get(gamepad[action], "-")
	var key: int = (keyboard1 if column == 0 else keyboard2)[action]
	return OS.get_keycode_string(key).to_upper() if key else "-"


## Assigns a key and swaps with whatever used it before.
func rebind(column: int, action: int, code: int) -> void:
	var target: Array = [keyboard1, gamepad, keyboard2][column]
	var old: int = target[action]
	for list: Array in ([gamepad] if column == 1 else [keyboard1, keyboard2]):
		for i in list.size():
			if list[i] == code:
				list[i] = old
	target[action] = code
	clear()


func clear() -> void:
	for i in 2:
		_held[i].clear()
		_latched[i] = 0
		_edges[i] = 0
	_fixed = { accept = false, back = false }


## Buttons for one simulation step. Taps shorter than a step are never lost.
func consume_fight(player: int) -> int:
	var bits := _latched[player]
	_latched[player] = 0
	for action: int in _held[player].values():
		bits |= 1 << action
	# One sidestep button goes into the background; with Down it goes towards the camera.
	var side_in := 1 << Fc.Btn.SIDE_IN
	var down := 1 << Fc.Btn.DOWN
	if bits & side_in and bits & down:
		bits = (bits & ~(side_in | down)) | (1 << Fc.Btn.SIDE_OUT)
	return bits & Fc.FIGHT_MASK


## Menu navigation since the last call: x, y, accept, back, pause.
func consume_menu(player: int) -> Dictionary:
	var e := _edges[player]
	_edges[player] = 0
	var has := func(action: int) -> int: return 1 if e & (1 << action) else 0
	var out := {
		x = has.call(Fc.Btn.RIGHT) - has.call(Fc.Btn.LEFT),
		y = has.call(Fc.Btn.DOWN) - has.call(Fc.Btn.UP),
		accept = bool(has.call(Fc.Btn.LK) or has.call(Fc.Btn.LP)),
		back = bool(has.call(Fc.Btn.HK)),
		pause = bool(has.call(Fc.Btn.PAUSE)),
	}
	if player == 0: # fixed keys, so menus stay usable whatever the bindings are
		out.accept = out.accept or _fixed.accept
		out.back = out.back or _fixed.back
		_fixed = { accept = false, back = false }
	return out


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT:
		clear() # key releases are not reported while another window is active


func _input(event: InputEvent) -> void:
	if event is InputEventKey:
		if event.echo:
			return
		var key: int = event.physical_keycode if event.physical_keycode else event.keycode
		if capture.is_valid():
			if event.pressed:
				_capture(key, false)
			return
		if event.pressed:
			if key == KEY_ENTER or key == KEY_KP_ENTER:
				_fixed.accept = not event.alt_pressed
			elif key == KEY_ESCAPE or key == KEY_BACKSPACE:
				_fixed.back = true
		_button(0, "k%d" % key, keyboard1.find(key), event.pressed)
		_button(1, "k%d" % key, keyboard2.find(key), event.pressed)
	elif event is InputEventJoypadButton:
		if capture.is_valid():
			if event.pressed:
				_capture(event.button_index, true)
			return
		_button(_pad_owner(event.device), "p%d_%d" % [event.device, event.button_index], gamepad.find(int(event.button_index)), event.pressed)
	elif event is InputEventJoypadMotion:
		_motion(event)


func _motion(event: InputEventJoypadMotion) -> void:
	var code := TRIGGER + event.axis
	if event.axis == JOY_AXIS_TRIGGER_LEFT or event.axis == JOY_AXIS_TRIGGER_RIGHT:
		if capture.is_valid():
			if event.axis_value > 0.6:
				_capture(code, true)
			return
		_button(_pad_owner(event.device), "p%d_%d" % [event.device, code], gamepad.find(code), event.axis_value > 0.4)
	elif event.axis == JOY_AXIS_LEFT_X or event.axis == JOY_AXIS_LEFT_Y:
		var actions := [Fc.Btn.LEFT, Fc.Btn.RIGHT] if event.axis == JOY_AXIS_LEFT_X else [Fc.Btn.UP, Fc.Btn.DOWN]
		for i in 2:
			_button(_pad_owner(event.device), "s%d_%d" % [event.device, actions[i]], actions[i], event.axis_value * (i * 2 - 1) > 0.5)


func _capture(code: int, from_pad: bool) -> void:
	var receiver := capture
	receiver.call(code, from_pad)


func _button(player: int, source: String, action: int, pressed: bool) -> void:
	var held := _held[player]
	if not pressed:
		held.erase(source)
	elif action >= 0 and not held.has(source):
		held[source] = action
		_latched[player] |= 1 << action
		_edges[player] |= 1 << action


## Outside of versus every gamepad belongs to player 1.
func _pad_owner(device: int) -> int:
	if not versus:
		return 0
	var pads := Input.get_connected_joypads()
	var second := pads.find(device) % 2 == 1
	return int(second != settings.pad_is_p2)
