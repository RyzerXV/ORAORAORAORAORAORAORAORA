class_name Cam
extends Camera3D
## Side-on camera: frames both fighters, orbits with sidesteps and plays the cinematic cuts.

const BASE_FOV := 50.0
const ARENA_RADIUS := 13.8 # stay inside the scenery ring of every arena
const MARGIN := 1.5
const MIN_HALF_WIDTH := 2.35

var shake_enabled := true
var focus := Vector3.ZERO

var _location := Vector3.ZERO
var _target := Vector3.FORWARD
var _fov := BASE_FOV
var _trauma := 0.0
var _clock := 0.0
var _snap := true
var _last_phase := -1
var _was_frozen := false


func _init() -> void:
	keep_aspect = Camera3D.KEEP_WIDTH
	near = 0.1
	far = 600.0


func shake(amount: float) -> void:
	_trauma = minf(1.0, _trauma + amount)


func snap() -> void:
	_snap = true


func _apply(location: Vector3, target: Vector3, wanted_fov: float, speed: float, delta: float) -> void:
	_clock += delta
	var blend := 1.0 if _snap else 1.0 - exp(-speed * delta)
	_snap = false
	_location = _location.lerp(location, blend)
	_target = _target.lerp(target, blend)
	_fov = lerpf(_fov, wanted_fov, blend)
	_trauma = maxf(0.0, _trauma - delta * 2.2)
	var amount := _trauma * _trauma if shake_enabled else 0.0
	look_at_from_position(_location, _target)
	rotate_object_local(Vector3.RIGHT, amount * 0.022 * (sin(_clock * 71.0) + sin(_clock * 113.0)))
	rotate_object_local(Vector3.UP, amount * 0.022 * (sin(_clock * 83.0 + 1.0) + sin(_clock * 127.0)))
	rotate_object_local(Vector3.BACK, amount * 0.028 * sin(_clock * 61.0 + 2.0))
	fov = _fov


func update_menu(in_focus: Vector3, distance: float, height: float, yaw_degrees: float, delta: float) -> void:
	focus = in_focus
	var yaw := deg_to_rad(yaw_degrees)
	_apply(focus + Vector3(cos(yaw) * distance, height, sin(yaw) * distance), focus, BASE_FOV, 5.0, delta)


func update_match(s: Dictionary, p0: Vector3, p1: Vector3, delta: float) -> void:
	var right: Vector3 = s.right
	var into := Vector3(right.z, 0, -right.x)
	var middle := (p0 + p1) * 0.5
	focus = middle
	var phase: int = s.phase
	var frozen: bool = s.freeze > 0
	if phase != _last_phase and phase in [Fc.Phase.INTRO, Fc.Phase.ROUND_CALL, Fc.Phase.WIN_POSE]:
		_snap = true
	if frozen != _was_frozen:
		_snap = true # hard cut into and out of the ultimate close-up
	_last_phase = phase
	_was_frozen = frozen
	var time: float = s.phase_frame / float(Fc.FPS)

	if phase == Fc.Phase.INTRO:
		# One sweeping close-up per fighter.
		var second: bool = s.phase_frame >= 85
		if s.phase_frame == 85:
			_snap = true
		var local := time - 85.0 / 60.0 if second else time
		var who := p1 if second else p0
		var toward := -right if second else right
		_apply(who + toward * (2.8 - 0.4 * local) - into * (1.4 - 0.9 * local) + Vector3(0, 1.0 + 0.4 * local, 0), who + Vector3(0, 1.22, 0), 48.0, 30.0, delta)
		return
	if frozen:
		var who := p0 if s.freeze_owner == 0 else p1
		var other := p1 if s.freeze_owner == 0 else p0
		var toward := Vector3(other.x - who.x, 0, other.z - who.z).normalized()
		var zoom: float = s.freeze / 48.0
		_apply(who + toward * (1.3 + 0.9 * zoom) - into * 1.1 + Vector3(0, 0.85, 0), who + Vector3(0, 1.18, 0), 46.0, 40.0, delta)
		return
	if phase >= Fc.Phase.WIN_POSE and s.round_winner < 2:
		var who := p1 if s.round_winner == 1 else p0
		var angle := deg_to_rad(-35.0 + 14.0 * minf(time, 6.0))
		_apply(who + (-into * cos(angle) + right * sin(angle)) * 3.3 + Vector3(0, 0.7, 0), who + Vector3(0, 1.05, 0), 48.0, 8.0, delta)
		return

	# Gameplay framing: keep both fighters inside the horizontal field of view.
	var separation := Vector2(p1.x - p0.x, p1.z - p0.z).length()
	var half_width := maxf(MIN_HALF_WIDTH, separation * 0.5 + MARGIN)
	var knockout: bool = phase == Fc.Phase.ROUND_OVER and s.phase_frame < 95
	if knockout:
		half_width *= 0.72
	var distance := half_width / tan(deg_to_rad(BASE_FOV * 0.5))
	# Near the arena edge the camera cannot back away further, so widen the lens instead.
	var flat := Vector2(middle.x, middle.z)
	var b := -flat.dot(Vector2(into.x, into.z))
	var room := -b + sqrt(maxf(0.0, b * b + ARENA_RADIUS * ARENA_RADIUS - flat.length_squared()))
	distance = minf(distance, maxf(2.5, room))
	var wanted := clampf(rad_to_deg(2.0 * atan(half_width / distance)), 30.0, 95.0)
	var lift := maxf(p0.y, p1.y) * 0.35
	_apply(middle * Vector3(1, 0, 1) - into * distance + Vector3(0, 1.18 + half_width * 0.1 + lift, 0), Vector3(middle.x, 1.0 + lift, middle.z), wanted, 5.0 if knockout else 10.0, delta)
