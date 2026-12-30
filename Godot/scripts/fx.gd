class_name Fx
extends Node3D
## Pooled particles, flash lights, shock spheres and limb trails.

const NUM_PARTICLES := 320
const NUM_FLASHES := 4
const TRAIL_LIFE := 0.13

var _multi := MultiMesh.new()
var _particles: Array[Dictionary] = []
var _next := 0
var _flashes: Array[Dictionary] = []
var _next_flash := 0
var _orbs: Array[MeshInstance3D] = []
var _trails: Array[Array] = [[], []]
var _trail_mesh := ImmediateMesh.new()


func _init() -> void:
	_multi.transform_format = MultiMesh.TRANSFORM_3D
	_multi.use_colors = true
	_multi.mesh = Art.mesh(1)
	_multi.instance_count = NUM_PARTICLES
	var node := MultiMeshInstance3D.new()
	node.multimesh = _multi
	node.material_override = Art.instanced(true)
	node.custom_aabb = AABB(Vector3(-20, -2, -20), Vector3(40, 20, 40))
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(node)
	for i in NUM_PARTICLES:
		_particles.append({ position = Vector3.ZERO, velocity = Vector3.ZERO, age = 1.0, life = 0.0, size = 1.0, gravity = 0.0 })
		_multi.set_instance_transform(i, Transform3D(Basis.from_scale(Vector3.ZERO), Vector3.ZERO))
	for i in NUM_FLASHES:
		var light := OmniLight3D.new()
		light.omni_range = 4.5
		light.visible = false
		add_child(light)
		var shock := MeshInstance3D.new()
		shock.mesh = Art.mesh(1)
		shock.material_override = _additive()
		shock.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		shock.visible = false
		add_child(shock)
		_flashes.append({ light = light, shock = shock, age = 1.0, life = 0.0, energy = 0.0, radius = 0.0, color = Color.WHITE })
	for i in 2:
		var orb := MeshInstance3D.new()
		orb.mesh = Art.mesh(1)
		orb.visible = false
		orb.scale = Vector3.ONE * 0.38
		add_child(orb)
		_orbs.append(orb)
	var trail := MeshInstance3D.new()
	trail.mesh = _trail_mesh
	trail.material_override = _additive()
	trail.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	trail.custom_aabb = AABB(Vector3(-20, -2, -20), Vector3(40, 20, 40))
	add_child(trail)


func _additive() -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.vertex_color_use_as_albedo = true
	return m


func burst(at: Vector3, color: Color, count: int, speed: float, size: float, life: float, gravity := 0.0, bias := Vector3.ZERO) -> void:
	for i in count:
		var direction := Vector3(randfn(0, 1), randfn(0, 1), randfn(0, 1)).normalized()
		var p := _particles[_next]
		p.position = at
		p.velocity = (direction + bias) * speed * randf_range(0.4, 1.0)
		p.age = 0.0
		p.life = life * randf_range(0.6, 1.0)
		p.size = size * randf_range(0.6, 1.3)
		p.gravity = gravity
		_multi.set_instance_color(_next, color)
		_next = (_next + 1) % NUM_PARTICLES


func flash(at: Vector3, color: Color, energy: float, life: float, shock_radius := 0.0) -> void:
	var f := _flashes[_next_flash]
	_next_flash = (_next_flash + 1) % NUM_FLASHES
	f.age = 0.0
	f.life = life
	f.energy = energy
	f.radius = shock_radius
	f.color = color
	f.light.position = at
	f.light.light_color = color
	f.light.visible = true
	f.shock.position = at


func impact(at: Vector3, direction: Vector3, element: int, heavy: bool, blocked: bool) -> void:
	var color := Color("8fc8ff") if blocked else Fc.ELEMENTS[element]
	burst(at, color, 8 if blocked else (28 if heavy else 13), 6.2 if heavy else 3.8, 0.055 if heavy else 0.04, 0.45 if heavy else 0.28, 6.0, direction * 0.8)
	if not blocked:
		burst(at, Color.WHITE, 8 if heavy else 4, 1.4, 0.11 if heavy else 0.07, 0.12)
	flash(at, color, 5.0 if heavy else 2.5, 0.2 if heavy else 0.12, 0.75 if heavy else 0.4)


## Call every frame; adds a point to the ribbon behind a striking limb.
func trail(player: int, at: Vector3, element: int, strong: bool) -> void:
	var color := Color("e8e8f0") if element == 0 else Fc.ELEMENTS[element]
	_trails[player].append({ position = at, age = 0.0, color = color, width = 0.13 if strong else 0.06 })


func projectile(player: int, alive: bool, at: Vector3, element: int) -> void:
	_orbs[player].visible = alive
	if alive:
		_orbs[player].material_override = Art.material(Fc.ELEMENTS[element], true)
		_orbs[player].position = at
		burst(at, Fc.ELEMENTS[element], 2, 0.8, 0.1, 0.25)


func clear() -> void:
	for p in _particles:
		p.age = p.life
	for f in _flashes:
		f.age = f.life
	for t in _trails:
		t.clear()
	for orb in _orbs:
		orb.visible = false


func advance(delta: float, camera: Vector3) -> void:
	var hidden := Transform3D(Basis.from_scale(Vector3.ZERO), Vector3.ZERO)
	for i in NUM_PARTICLES:
		var p := _particles[i]
		if p.life <= 0.0:
			continue
		p.age += delta
		if p.age >= p.life:
			p.life = 0.0
			_multi.set_instance_transform(i, hidden)
			continue
		p.velocity.y -= p.gravity * delta
		p.position += p.velocity * delta
		if p.position.y < 0.02:
			p.position.y = 0.02
			p.velocity = Vector3(p.velocity.x * 0.5, absf(p.velocity.y) * 0.5, p.velocity.z * 0.5)
		# Stretch along the velocity so fast particles read as sparks.
		var speed: float = p.velocity.length()
		var size: float = p.size * (1.0 - p.age / p.life)
		var forward: Vector3 = p.velocity / speed if speed > 0.01 else Vector3.RIGHT
		var side := forward.cross(Vector3.UP if absf(forward.y) < 0.95 else Vector3.RIGHT).normalized()
		_multi.set_instance_transform(i, Transform3D(Basis(forward * size * (1.0 + speed / 1.6), side.cross(forward) * size, side * size), p.position))
	for f in _flashes:
		var t: float = f.age / f.life if f.life > 0.0 else 1.0
		f.light.visible = t < 1.0
		f.shock.visible = t < 1.0 and f.radius > 0.0
		if t < 1.0:
			f.light.light_energy = f.energy * (1.0 - t)
			f.shock.scale = Vector3.ONE * f.radius * (0.35 + 0.65 * sqrt(t))
			f.shock.material_override.albedo_color = Color(f.color, 0.38 * (1.0 - t))
			f.age += delta
	_draw_trails(delta, camera)


func _draw_trails(delta: float, camera: Vector3) -> void:
	_trail_mesh.clear_surfaces()
	for points in _trails:
		for point: Dictionary in points:
			point.age += delta
		while not points.is_empty() and points[0].age > TRAIL_LIFE:
			points.pop_front()
		if points.size() < 3:
			continue
		_trail_mesh.surface_begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
		for i in points.size():
			var point: Dictionary = points[i]
			var along: Vector3 = points[mini(i + 1, points.size() - 1)].position - points[maxi(i - 1, 0)].position
			var side := along.cross(camera - point.position).normalized()
			var life: float = 1.0 - point.age / TRAIL_LIFE
			_trail_mesh.surface_set_color(Color(point.color, life * 0.7))
			_trail_mesh.surface_add_vertex(point.position + side * point.width * life)
			_trail_mesh.surface_set_color(Color(point.color, life * 0.7))
			_trail_mesh.surface_add_vertex(point.position - side * point.width * life)
		_trail_mesh.surface_end()
