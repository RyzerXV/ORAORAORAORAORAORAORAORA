class_name Arena
extends Node3D
## Builds one arena from the core's description: scenery, light, weather, moving parts and breakable props.

enum Anim { NONE, PULSE, SWAY, SPIN, CROWD, DRIVE }
enum Weather { NONE, RAIN, PETALS, SPARKS, SNOW, CONFETTI }

const NUM_DROPS := 130
const GRAVITY := 9.8

var index := -1
var environment := Environment.new()
var sun := DirectionalLight3D.new()

var _clock := 0.0
var _excitement := 0.0
var _animated: Array[Dictionary] = []
var _perimeter: Array[MeshInstance3D] = []
var _props: Array[Dictionary] = []
var _lamps: Array[Dictionary] = []
var _debris: Array[Dictionary] = []
var _drops: MultiMesh
var _drop_position := PackedVector3Array()
var _drop_velocity := PackedVector3Array()
var _drop_size := Vector3.ONE
var _drop_spin := 0.0


func _init(core: IronCore, in_index: int) -> void:
	index = in_index
	var def := core.stage(index)
	_build_light(def)

	# Everything that shares a mesh and a material is drawn in one call.
	var groups := {}
	for part: Dictionary in def.parts:
		if part.perimeter:
			var mesh := Art.instance(part)
			add_child(mesh)
			_perimeter.append(mesh)
			continue
		var key := [part.shape, part.glow]
		if not groups.has(key):
			groups[key] = []
		groups[key].append(part)
	for key: Array in groups:
		var list: Array = groups[key]
		var multi := _multimesh(Art.mesh(key[0]), key[1], list.size(), not key[1])
		for i in list.size():
			var part: Dictionary = list[i]
			multi.set_instance_transform(i, part.transform)
			multi.set_instance_color(i, part.color)
			if part.anim != Anim.NONE:
				_animated.append({ multi = multi, i = i, rest = part.transform, anim = part.anim, phase = part.phase })

	for source: Dictionary in def.props:
		var prop := { position = source.position, broken = false, pieces = [] }
		for part: Dictionary in source.parts:
			part.transform.origin += source.position
			var mesh := Art.instance(part)
			add_child(mesh)
			prop.pieces.append({ node = mesh, rest = part.transform })
		_props.append(prop)
	_build_weather(def.weather)


func _build_light(def: Dictionary) -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = def.sky
	sky_material.sky_horizon_color = def.sky.lerp(def.fog, 0.6)
	sky_material.ground_horizon_color = sky_material.sky_horizon_color
	sky_material.ground_bottom_color = def.fog.darkened(0.4)
	sky_material.sun_angle_max = 0.0
	environment.background_mode = Environment.BG_SKY
	environment.sky = Sky.new()
	environment.sky.sky_material = sky_material
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	environment.ambient_light_color = def.ambient
	# Bright arenas share a fixed light budget, so skin and snow never burn out.
	var budget: float = def.ambient.get_luminance() * 0.65 + def.sun.get_luminance() * def.sun_energy * 0.3
	var exposure := minf(1.0, 0.75 / budget)
	environment.ambient_light_energy = 0.65 * exposure
	environment.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	environment.fog_enabled = true
	environment.fog_light_color = def.fog
	environment.fog_density = def.fog_density * 0.35
	environment.fog_sky_affect = 0.0
	environment.glow_enabled = true
	environment.glow_intensity = 0.5
	environment.glow_bloom = 0.04

	sun.light_color = def.sun
	sun.light_energy = def.sun_energy * 0.3 * exposure
	sun.basis = Basis.looking_at(def.sun_direction)
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_ORTHOGONAL
	sun.directional_shadow_max_distance = 32.0
	sun.shadow_blur = 1.2
	add_child(sun)
	for source: Dictionary in def.lights:
		var lamp := OmniLight3D.new()
		lamp.position = source.position
		lamp.light_color = source.color
		lamp.omni_range = source.radius
		lamp.light_energy = source.energy * 1.4
		add_child(lamp)
		_lamps.append({ node = lamp, energy = lamp.light_energy, flicker = source.flicker })


func _multimesh(mesh: Mesh, glow: bool, count: int, shadows: bool) -> MultiMesh:
	var multi := MultiMesh.new()
	multi.transform_format = MultiMesh.TRANSFORM_3D
	multi.use_colors = true
	multi.mesh = mesh
	multi.instance_count = count
	var node := MultiMeshInstance3D.new()
	node.multimesh = multi
	node.material_override = Art.instanced(glow)
	node.custom_aabb = AABB(Vector3(-400, -50, -400), Vector3(800, 400, 800))
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if shadows else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(node)
	return multi


func _build_weather(weather: int) -> void:
	if weather == Weather.NONE:
		return
	var colors: Array[Color] = [Color.WHITE]
	var glow := false
	var low := Vector3.ZERO
	var high := Vector3.ZERO
	match weather:
		Weather.RAIN:
			_drop_size = Vector3(0.01, 0.46, 0.01)
			colors = [Color("8fa8e8")]
			low = Vector3(0.6, -16, 0)
			high = Vector3(0.6, -14, 0)
			glow = true
		Weather.PETALS:
			_drop_size = Vector3(0.07, 0.01, 0.05)
			colors = [Color("f7a8c4")]
			low = Vector3(0.4, -0.9, -0.3)
			high = Vector3(1.1, -0.5, 0.3)
			_drop_spin = 2.4
		Weather.SPARKS:
			_drop_size = Vector3.ONE * 0.03
			colors = [Color("ff9030")]
			low = Vector3(-0.3, 0.6, -0.3)
			high = Vector3(0.3, 1.9, 0.3)
			glow = true
		Weather.SNOW:
			_drop_size = Vector3.ONE * 0.05
			low = Vector3(0.6, -1.9, -0.4)
			high = Vector3(1.7, -1.1, 0.4)
			glow = true
		Weather.CONFETTI:
			_drop_size = Vector3(0.07, 0.01, 0.07)
			colors = [Color("e8b020"), Color("b02a24"), Color("f4f0e0")]
			low = Vector3(-0.3, -0.8, -0.3)
			high = Vector3(0.3, -0.4, 0.3)
			_drop_spin = 3.8
	_drops = _multimesh(Art.mesh(1 if weather == Weather.SNOW else 0), glow, NUM_DROPS, false)
	for i in NUM_DROPS:
		_drop_position.append(Vector3(randf_range(-14, 14), randf_range(0, 9), randf_range(-12, 12)))
		_drop_velocity.append(Vector3(randf_range(low.x, high.x), randf_range(low.y, high.y), randf_range(low.z, high.z)))
		_drops.set_instance_color(i, colors[i % colors.size()])


func _process(delta: float) -> void:
	_clock += delta
	_excitement = maxf(0.0, _excitement - delta * 0.5)
	for item in _animated:
		var rest: Transform3D = item.rest
		var t: float = _clock + item.phase
		match item.anim:
			Anim.PULSE:
				rest.basis = rest.basis * (1.0 + 0.04 * sin(t * 3.0))
			Anim.SWAY:
				rest.basis = Basis(Vector3.BACK, 0.06 * sin(t)) * Basis(Vector3.RIGHT, 0.04 * sin(t * 1.3)) * rest.basis
			Anim.SPIN:
				rest.basis = Basis(rest.basis.x.normalized(), 0.31 * _clock * item.phase) * rest.basis
			Anim.CROWD:
				rest.origin.y += absf(sin(t * (3.0 + 2.0 * minf(1.0, _excitement)))) * (0.05 + 0.34 * _excitement)
			Anim.DRIVE:
				var direction := 1.0 if rest.origin.z > 0.0 else -1.0
				rest.origin.x = direction * (fposmod(t * 4.2 + rest.origin.x + 90.0, 80.0) - 40.0)
		item.multi.set_instance_transform(item.i, rest)
	for i in _lamps.size():
		if _lamps[i].flicker:
			_lamps[i].node.light_energy = _lamps[i].energy * (0.85 + 0.1 * sin(_clock * 17.0 + i * 2.0) + 0.05 * sin(_clock * 41.0 + i))
	_move_drops(delta)
	_move_debris(delta)


func _move_drops(delta: float) -> void:
	for i in _drop_position.size():
		var p := _drop_position[i] + _drop_velocity[i] * delta
		if p.y < 0.0 or p.y > 9.0:
			p = Vector3(randf_range(-14, 14), 9.0 if _drop_velocity[i].y < 0.0 else 0.0, randf_range(-12, 12))
		if p.x > 14.0:
			p.x -= 28.0
		_drop_position[i] = p
		var orientation := Basis.IDENTITY
		if _drop_spin > 0.0:
			orientation = Basis(Vector3(1, 0.4, 0.6).normalized(), _clock * _drop_spin + i)
		_drops.set_instance_transform(i, Transform3D(orientation.scaled_local(_drop_size), p))


## Shatters props near a wall impact. Returns true if something broke.
func break_props(at: Vector3, direction: Vector3) -> bool:
	var any := false
	for prop in _props:
		if prop.broken or Vector2(prop.position.x - at.x, prop.position.z - at.z).length() > 2.3:
			continue
		prop.broken = true
		any = true
		for piece: Dictionary in prop.pieces:
			piece.node.visible = true
			_debris.append({ node = piece.node, axis = Vector3(randf_range(-1, 1), randf_range(-1, 1), randf_range(-1, 1)).normalized(), spin = randf_range(3, 9),
				velocity = direction.normalized() * randf_range(2.5, 4.8) + Vector3(randf_range(-1.2, 1.2), randf_range(2.5, 4.8), randf_range(-1.2, 1.2)) })
	return any


func _move_debris(delta: float) -> void:
	for piece in _debris:
		var node: MeshInstance3D = piece.node
		if piece.velocity.length_squared() < 0.02 and node.position.y < 0.3:
			continue
		piece.velocity.y -= GRAVITY * delta
		node.position += piece.velocity * delta
		node.basis = Basis(piece.axis, piece.spin * delta) * node.basis
		var rest_height := minf(0.25, node.basis.get_scale().length() * 0.25)
		if node.position.y < rest_height:
			node.position.y = rest_height
			piece.velocity = Vector3(piece.velocity.x * 0.55, absf(piece.velocity.y) * 0.3, piece.velocity.z * 0.55)
			piece.spin *= 0.5
			if piece.velocity.length() < 0.4:
				piece.velocity = Vector3.ZERO


func reset_props() -> void:
	_debris.clear()
	for prop in _props:
		prop.broken = false
		for piece: Dictionary in prop.pieces:
			piece.node.transform = piece.rest


func cheer(amount: float) -> void:
	_excitement = minf(1.5, _excitement + amount)


## Hides border pieces standing between the camera and the fighters.
func update_occlusion(camera: Vector3, focus: Vector3) -> void:
	var axis := Vector2(camera.x - focus.x, camera.z - focus.z).normalized()
	for mesh in _perimeter:
		mesh.visible = not _blocks(mesh.position, focus, axis)
	for prop in _props:
		if not prop.broken:
			var shown := not _blocks(prop.position, focus, axis)
			for piece: Dictionary in prop.pieces:
				piece.node.visible = shown


func _blocks(at: Vector3, focus: Vector3, axis: Vector2) -> bool:
	return Vector2(at.x - focus.x, at.z - focus.z).dot(axis) > 1.2
