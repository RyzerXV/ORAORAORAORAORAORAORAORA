class_name Fighter
extends Node3D
## Shows one fighter. The pose comes from the core; nothing here affects the match.

const PARENTS := [-1, 0, 1, 1, 3, 1, 5, 0, 7, 0, 9]

var core: IronCore
var slot := 0
var strike_point := Vector3.ZERO

var _joints: Array[Node3D] = []
var _meshes: Array[MeshInstance3D] = []
var _rage := OmniLight3D.new()
var _overlay := StandardMaterial3D.new()
var _flash := 0.0
var _clock := 0.0


func _init(in_core: IronCore, in_slot: int) -> void:
	core = in_core
	slot = in_slot
	for parent in PARENTS:
		var joint := Node3D.new()
		(self if parent < 0 else _joints[parent]).add_child(joint)
		_joints.append(joint)
	_rage.omni_range = 3.2
	_rage.light_energy = 0.0
	_rage.position = Vector3(0.4, 0.2, 0)
	_joints[1].add_child(_rage)
	_overlay.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_overlay.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	_overlay.blend_mode = BaseMaterial3D.BLEND_MODE_ADD


func build(index: int, alternate_colors: bool) -> void:
	for mesh in _meshes:
		mesh.queue_free()
	_meshes.clear()
	for part: Dictionary in core.build_body(slot, index, alternate_colors):
		var mesh := Art.instance(part, true)
		_joints[part.joint].add_child(mesh)
		_meshes.append(mesh)
	_rage.light_color = core.fighter_info(index).glow
	_flash = 0.0
	_set_overlay(false)


## Brief additive flash when hit.
func flash(color: Color, strength: float) -> void:
	_overlay.albedo_color = Color(color, strength)
	_flash = strength
	_set_overlay(true)


func update_match(player: Dictionary, alpha: float, delta: float) -> void:
	core.animate_match(slot, alpha, delta)
	var pose := core.body(slot)
	_apply(pose, pose.position, pose.facing)
	_clock += delta
	_rage.light_energy = 2.2 + 0.8 * sin(_clock * 14.0) if player.rage else 0.0
	if _flash > 0.0:
		_flash -= delta * 6.0
		_overlay.albedo_color.a = maxf(_flash, 0.0)
		if _flash <= 0.0:
			_set_overlay(false)


func update_showcase(at: Vector3, yaw_degrees: float, delta: float, celebrate: bool) -> void:
	core.animate_showcase(slot, delta, celebrate)
	_apply(core.body(slot), at, Basis(Vector3.UP, -deg_to_rad(yaw_degrees)))
	_rage.light_energy = 0.0


func chest() -> Vector3:
	return _joints[1].global_position


func _apply(pose: Dictionary, at: Vector3, facing: Basis) -> void:
	transform = Transform3D(facing.scaled(Vector3.ONE * pose.scale), at)
	for i in _joints.size():
		_joints[i].transform = pose.joints[i]
	strike_point = transform * pose.strike


func _set_overlay(enabled: bool) -> void:
	for mesh in _meshes:
		mesh.material_overlay = _overlay if enabled else null
