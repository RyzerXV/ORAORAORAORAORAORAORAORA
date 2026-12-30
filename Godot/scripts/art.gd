class_name Art
## Shared primitive meshes and colour-cached materials.

static var _meshes: Array[Mesh] = []
static var _materials := {}


## shape: 0 cube, 1 sphere, 2 cylinder, 3 cone. All fit a 1 m cube.
static func mesh(shape: int) -> Mesh:
	if _meshes.is_empty():
		var cube := BoxMesh.new()
		var sphere := SphereMesh.new()
		sphere.radial_segments = 24
		sphere.rings = 12
		var cylinder := CylinderMesh.new()
		cylinder.top_radius = 0.5
		cylinder.bottom_radius = 0.5
		cylinder.height = 1.0
		cylinder.radial_segments = 24
		cylinder.rings = 1
		var cone: CylinderMesh = cylinder.duplicate()
		cone.top_radius = 0.0
		_meshes = [cube, sphere, cylinder, cone]
	return _meshes[shape]


static func material(color: Color, glow: bool, skin := false) -> StandardMaterial3D:
	var key := [color, glow, skin]
	if not _materials.has(key):
		var m := StandardMaterial3D.new()
		m.albedo_color = color
		if glow:
			m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
			m.albedo_color = Color(color.r * 1.35, color.g * 1.35, color.b * 1.35)
		else:
			m.roughness = 0.6
			m.metallic_specular = 0.35
			if skin: # fighters get a light edge so they read against dark arenas
				m.rim_enabled = true
				m.rim = 0.35
				m.rim_tint = 0.35
		_materials[key] = m
	return _materials[key]


## Material for MultiMesh instances, which carry their colour per instance.
static func instanced(glow: bool) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.vertex_color_use_as_albedo = true
	m.vertex_color_is_srgb = true
	m.roughness = 0.75
	m.metallic_specular = 0.3
	if glow:
		m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	return m


static func instance(part: Dictionary, skin := false) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	node.mesh = mesh(part.shape)
	node.material_override = material(part.color, part.glow, skin)
	node.transform = part.transform
	if part.glow:
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return node
