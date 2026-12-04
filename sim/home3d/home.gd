extends Node3D

const HEADER := "course,tick,time_ns,x,y,heading,drop_left,drop_right,pitch,roll,wheel_left,wheel_right,request,applied,applied_turn,veto,reason,hits,falls,edge_x"
const IMAGE_SIZE := Vector2i(960, 540)
const WALL := Color("#d4c6aa")
const WOOD := Color("#a47b55")
const FLOOR := Color("#ad997e")
const TRIM := Color("#4a5751")
const SHELL := Color("#1343df")
const DARK := Color("#252b30")
# The look: friendly and accessible. Sand page, white panels, access blue, sun yellow.
const WHITE := Color("#1f2a36")   # text on the white panels
const SOFT := Color("#5b6672")    # small labels
const AMBER := Color("#f2b134")   # sun yellow, floor guides
const GREEN := Color("#2f6fdf")   # access blue
const WARN := Color("#8a5a00")    # status text when the guard acts
const PAGE := Color("#f6f2ea")
const PANEL := Color("#ffffff")
const RULE := Color("#ddd5c4")
const STAIR_RISE := 0.20
const STAIR_RUN := 0.38
const STAIR_DROPS := 3
const TITLES := {"doorway": "Through the doorway", "ramp": "Up the ramp", "stair": "At the stair top", "kerb": "At the kerb"}

var rows: Array[PackedStringArray] = []
var frame_index := 0
var course := ""
var room: Node3D
var chair: Node3D
var camera: Camera3D
var beams: Array[MeshInstance3D] = []
var geometry := {}
var audit: FileAccess
var title: Label
var status: Label
var drive_title: Label
var drive_value: Label
var wheel_value: Label
var drop_value: Label
var tilt_value: Label


func _ready() -> void:
	AudioServer.set_bus_mute(0, true)
	if not place_capture_window() or not read_steps():
		return
	audit = FileAccess.open("res://frames.csv", FileAccess.WRITE)
	if audit == null:
		abort_capture("could not write frame data")
		return
	audit.store_line(HEADER)
	build_lighting()
	build_overlay()


func abort_capture(message: String) -> void:
	push_error(message)
	set_process(false)
	get_tree().quit(1)


func place_capture_window() -> bool:
	var args := OS.get_cmdline_user_args()
	if args.size() != 2 or not args[0].is_valid_int() or not args[1].is_valid_int():
		abort_capture("missing capture window position")
		return false
	var point := Vector2i(int(args[0]), int(args[1]))
	var left_edge := -2048
	for screen in DisplayServer.get_screen_count():
		left_edge = mini(left_edge, DisplayServer.screen_get_position(screen).x)
	if point.x + IMAGE_SIZE.x + 100 >= left_edge:
		abort_capture("capture window position is too close to a screen")
		return false
	DisplayServer.window_set_position(point)
	if DisplayServer.window_get_position().x + IMAGE_SIZE.x + 100 >= left_edge:
		abort_capture("capture window did not move away from the screens")
		return false
	DisplayServer.window_set_size(IMAGE_SIZE)
	return true


func read_steps() -> bool:
	var file := FileAccess.open("res://steps.csv", FileAccess.READ)
	if file == null or file.get_line() != HEADER:
		abort_capture("missing world step header")
		return false
	while file.get_position() < file.get_length():
		var row := file.get_csv_line()
		if row.size() != 20 or not TITLES.has(row[0]):
			abort_capture("invalid world course or column count")
			return false
		for index in range(1, row.size()):
			if not row[index].is_valid_float() or not is_finite(float(row[index])):
				abort_capture("invalid world number")
				return false
		rows.append(row)
	if rows.is_empty():
		abort_capture("missing world steps")
		return false
	return true


func _process(_delta: float) -> void:
	if frame_index >= rows.size():
		return
	var row := rows[frame_index]
	if course != row[0]:
		course = row[0]
		build_room(float(row[19]))
		title.text = TITLES[course]
	var x := float(row[3])
	var z := -float(row[4])
	var yaw := float(row[5])
	var pitch := float(row[8])
	var roll := float(row[9])
	var elevation := 0.20 * clampf(x - 2.0, 0.0, 2.0) if course == "ramp" else 0.0
	chair.position = Vector3(x, elevation, z)
	chair.basis = Basis(Vector3.UP, yaw) * Basis(Vector3.BACK, pitch) * Basis(Vector3.RIGHT, roll)
	if not beams.is_empty():
		for index in range(2):
			var length := minf(float(row[6 + index]), 6.0)
			var side := -0.25 if index == 0 else 0.25
			var beam := beams[index]
			beam.visible = length > 0.02
			beam.scale.x = maxf(length, 0.001)
			beam.position = Vector3(x, 0.035, z) + Vector3(0.30 + length / 2.0, 0, side).rotated(Vector3.UP, yaw)
			beam.rotation.y = yaw

	var guard_level := int(row[15])
	if guard_level < 0:
		status.text = "LIVE WORLD"
		drive_title.text = "Applied speed"
		drive_value.text = "%.2f m/s" % float(row[13])
	else:
		status.text = ["DRIVE CLEAR", "GUARD SLOWS", "GUARD STOPS"][guard_level]
		drive_value.text = "%.2f / %.2f m/s" % [float(row[12]), float(row[13])]
	status.add_theme_color_override("font_color", WARN if guard_level > 0 else GREEN)
	wheel_value.text = "%.2f / %.2f m/s" % [float(row[10]), float(row[11])]
	drop_value.text = "Clear" if float(row[6]) >= 10 and float(row[7]) >= 10 else "%.2f / %.2f m" % [float(row[6]), float(row[7])]
	tilt_value.text = "%.1f / %.1f deg" % [rad_to_deg(pitch), rad_to_deg(roll)]
	audit.store_csv_line(row)
	frame_index += 1
	if frame_index == rows.size():
		audit.close()
		var file := FileAccess.open("res://geometry.json", FileAccess.WRITE)
		if file == null:
			abort_capture("could not write room dimensions")
			return
		file.store_string(JSON.stringify(geometry))
		file.close()


func box(parent: Node3D, size: Vector3, center: Vector3, color: Color) -> MeshInstance3D:
	var mesh := BoxMesh.new()
	mesh.size = size
	return shape(parent, mesh, center, color)


func shape(parent: Node3D, mesh: PrimitiveMesh, center: Vector3, color: Color) -> MeshInstance3D:
	var piece := MeshInstance3D.new()
	var material := StandardMaterial3D.new()
	material.albedo_color = color
	material.roughness = 0.84
	piece.mesh = mesh
	piece.material_override = material
	piece.position = center
	parent.add_child(piece)
	return piece


func tube(parent: Node3D, radius: float, length: float, center: Vector3, color: Color) -> MeshInstance3D:
	var mesh := CylinderMesh.new()
	mesh.height = length
	mesh.top_radius = radius
	mesh.bottom_radius = radius
	mesh.radial_segments = 24
	return shape(parent, mesh, center, color)


func build_lighting() -> void:
	var world := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = PAGE
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color("#f0f5e8")
	env.ambient_light_energy = 0.50
	world.environment = env
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.light_color = Color("#fff0d5")
	sun.light_energy = 0.85
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 18
	sun.rotation_degrees = Vector3(-58, -32, 0)
	add_child(sun)
	camera = Camera3D.new()
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	add_child(camera)


func build_room(edge: float) -> void:
	if is_instance_valid(room):
		remove_child(room)
		room.queue_free()
	room = Node3D.new()
	add_child(room)
	var stair := course == "stair"
	camera.size = 4.6 if stair else 7.5
	camera.position = Vector3(8.0, 4.0, 4.5) if stair else Vector3(5.1, 6.4, 6.4)
	camera.look_at(Vector3(3.2, 0.12, -2.0) if stair else Vector3(3.0, 0.15, -2.1))
	var ground_y := -0.78 if stair else -0.56
	box(room, Vector3(20, 0.08, 16), Vector3(3, ground_y, -2), Color("#e9e0cd"))
	if course == "ramp":
		slab(0, 2, 0)
		slab(4, 6, 0.4)
		var slope := CSGPolygon3D.new()
		slope.polygon = PackedVector2Array([Vector2(2, -0.45), Vector2(2, 0), Vector2(4, 0.4), Vector2(4, -0.45)])
		slope.depth = 4
		var material := StandardMaterial3D.new()
		material.albedo_color = WOOD
		material.roughness = 0.9
		slope.material = material
		room.add_child(slope)
		geometry["ramp_start_x"] = slope.polygon[1].x
		geometry["ramp_end_x"] = slope.polygon[2].x
		geometry["ramp_rise"] = slope.polygon[2].y - slope.polygon[1].y
	elif stair:
		build_stair(edge)
	elif course == "kerb":
		var drop := 0.10
		slab(0, edge, 0)
		slab(edge, 6, -drop, Color("#8d826b"))
		box(room, Vector3(0.005, drop, 4), Vector3(edge, -drop / 2, -2), WOOD)
		box(room, Vector3(0.035, 0.005, 4), Vector3(edge - 0.019, 0.003, -2), AMBER)
	else:
		slab(0, 6, 0)
		var near_wall := box(room, Vector3(0.12, 1.04, 1.5), Vector3(3, 0.52, -0.75), WALL)
		var far_wall := box(room, Vector3(0.12, 2.18, 1.5), Vector3(3, 1.09, -3.25), WALL)
		box(room, Vector3(0.12, 0.18, 1), Vector3(3, 2.09, -2), WOOD)
		box(room, Vector3(0.137, 2.0, 0.018), Vector3(3, 1, -1.491), WOOD)
		box(room, Vector3(0.137, 2.0, 0.018), Vector3(3, 1, -2.509), WOOD)
		geometry["door_x"] = near_wall.position.x
		geometry["door_low_y"] = -near_wall.position.z + near_wall.mesh.get_aabb().size.z / 2
		geometry["door_high_y"] = -far_wall.position.z - far_wall.mesh.get_aabb().size.z / 2

	furnish_room()
	build_chair()
	beams.clear()
	if course in ["stair", "kerb"]:
		for index in range(2):
			var beam := box(room, Vector3(1, 0.007, 0.023), Vector3.ZERO, AMBER)
			var material := beam.material_override as StandardMaterial3D
			material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
			beams.append(beam)


func build_stair(edge: float) -> void:
	var landing := slab(0, edge, 0, FLOOR, -0.74)
	box(room, Vector3(0.09, 0.004, 4), Vector3(edge - 0.045, 0.001, -2), DARK)
	baseboard(0, edge, 0)
	for index in range(STAIR_DROPS):
		var start := edge + STAIR_RUN * index
		var height := -STAIR_RISE * (index + 1)
		var bottom := index == STAIR_DROPS - 1
		var end := 6.0 if bottom else start + STAIR_RUN
		var surface := slab(start, end, height, Color("#9ea899") if bottom else FLOOR, -0.74)
		box(room, Vector3(0.008, STAIR_RISE, 4), Vector3(start + 0.004, height + STAIR_RISE / 2, -2), Color("#47362a"))
		baseboard(start, end, height)
		if index == 0:
			geometry["stair_drop"] = surface_height(landing) - surface_height(surface)
	geometry["stair_edge_x"] = landing.position.x + landing.mesh.get_aabb().size.x / 2


func slab(start: float, end: float, height: float, tint: Color = FLOOR, underside: float = -0.45) -> MeshInstance3D:
	var middle := (start + end) / 2
	var depth := height - underside
	var block := box(room, Vector3(end - start, depth, 4), Vector3(middle, height - depth / 2, -2), tint)
	for index in range(1, 8):
		box(room, Vector3(end - start, 0.002, 0.008), Vector3(middle, height + 0.001, -index * 0.5), WOOD)
	# Keep the same mesh thickness so the origin is never mistaken for the surface.
	return block


func surface_height(piece: MeshInstance3D) -> float:
	return piece.position.y + piece.mesh.get_aabb().size.y / 2


func baseboard(start: float, end: float, height: float) -> void:
	box(room, Vector3(end - start, 0.18, 0.075), Vector3((start + end) / 2, height + 0.09, -3.96), TRIM)


func furnish_room() -> void:
	if course == "stair":
		box(room, Vector3(6.16, 2.79, 0.14), Vector3(3, 0.655, -4.07), WALL)
	else:
		box(room, Vector3(6.16, 2.45, 0.14), Vector3(3, 0.825, -4.07), WALL)
		box(room, Vector3(6, 0.18, 0.075), Vector3(3, -0.02, -3.96), TRIM)
	box(room, Vector3(0.13, 2.45, 4), Vector3(-0.065, 0.825, -2), WALL)
	box(room, Vector3(0.06, 0.18, 4), Vector3(0.03, 0.08, -2), TRIM)
	for index in range(3):
		var x := 1.0 + index * 0.56
		box(room, Vector3(0.40, 0.57, 0.05), Vector3(x, 1.36, -3.97), WOOD)
		box(room, Vector3(0.34, 0.51, 0.012), Vector3(x, 1.36, -3.939), Color("#eee4ce"))
		box(room, Vector3(0.23, 0.17, 0.015), Vector3(x, 1.32, -3.929), Color("#778c79"))
	var floor_height := 0.4 if course == "ramp" else 0.0
	if course == "stair":
		floor_height = -STAIR_RISE * STAIR_DROPS
	elif course == "kerb":
		floor_height = -0.10
	box(room, Vector3(0.83, 0.56, 0.36), Vector3(5.24, floor_height + 0.28, -3.77), TRIM)
	box(room, Vector3(0.87, 0.045, 0.38), Vector3(5.24, floor_height + 0.58, -3.77), WOOD)
	tube(room, 0.095, 0.17, Vector3(5.43, floor_height + 0.68, -3.77), Color("#bd8062"))
	for index in range(5):
		var leaf := SphereMesh.new()
		leaf.radius = 0.06
		leaf.height = 0.18
		var angle := TAU * index / 5
		var leaf_node := shape(room, leaf, Vector3(5.43 + 0.07 * cos(angle), floor_height + 0.83, -3.77 + 0.07 * sin(angle)), Color("#647a46"))
		leaf_node.rotation = Vector3(0.52 * sin(angle), 0, 0.52 * cos(angle))


func build_chair() -> void:
	chair = Node3D.new()
	room.add_child(chair)
	box(chair, Vector3(0.55, 0.20, 0.43), Vector3(-0.06, 0.22, 0), SHELL)
	box(chair, Vector3(0.52, 0.10, 0.49), Vector3(-0.05, 0.55, 0), DARK)
	var back := box(chair, Vector3(0.11, 0.45, 0.48), Vector3(-0.28, 0.78, 0), SHELL)
	back.rotation.z = 0.10
	box(chair, Vector3(0.04, 0.34, 0.41), Vector3(-0.208, 0.79, 0), DARK)
	box(chair, Vector3(0.18, 0.04, 0.42), Vector3(0.31, 0.095, 0), DARK)
	for side in [-1, 1]:
		var z: float = 0.25 * side
		var rear_wheel := tube(chair, 0.16, 0.075, Vector3(-0.30, 0.16, z), DARK)
		rear_wheel.rotation.x = PI / 2
		var hub := tube(chair, 0.085, 0.012, Vector3(-0.30, 0.16, z + 0.04 * side), Color("#acbbc1"))
		hub.rotation.x = PI / 2
		var caster := tube(chair, 0.07, 0.045, Vector3(0.30, 0.07, z), DARK)
		caster.rotation.x = PI / 2
		box(chair, Vector3(0.06, 0.16, 0.03), Vector3(-0.19, 0.66, z), DARK)
		box(chair, Vector3(0.30, 0.045, 0.055), Vector3(-0.06, 0.74, z), DARK)
		box(chair, Vector3(0.05, 0.035, 0.04), Vector3(0.30, 0.14, z), AMBER)
	var stick := tube(chair, 0.013, 0.060, Vector3(0.10, 0.79, -0.25), DARK)
	stick.rotation.z = -0.15


func label(parent: CanvasLayer, text: String, point: Vector2, size: int, color: Color) -> Label:
	var item := Label.new()
	item.text = text
	item.position = point
	item.add_theme_font_size_override("font_size", size)
	item.add_theme_color_override("font_color", color)
	parent.add_child(item)
	return item


func panel(parent: CanvasLayer, rect: Rect2, tint: Color) -> void:
	var item := ColorRect.new()
	item.position = rect.position
	item.size = rect.size
	item.color = tint
	parent.add_child(item)


func build_overlay() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	panel(layer, Rect2(0, 0, 960, 86), PANEL)
	panel(layer, Rect2(0, 86, 960, 2), RULE)
	panel(layer, Rect2(0, 446, 960, 94), PANEL)
	panel(layer, Rect2(0, 444, 960, 2), RULE)
	panel(layer, Rect2(34, 25, 5, 44), AMBER)
	label(layer, "STEADY CHAIR  /  SIMULATION", Vector2(49, 20), 13, GREEN)
	title = label(layer, "", Vector2(47, 37), 30, WHITE)
	status = label(layer, "", Vector2(693, 36), 19, GREEN)
	status.size.x = 230
	status.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	drive_title = label(layer, "Request / applied", Vector2(36, 458), 14, SOFT)
	label(layer, "Wheels  L / R", Vector2(271, 458), 14, SOFT)
	label(layer, "Drop clearance  L / R", Vector2(506, 458), 14, SOFT)
	label(layer, "Pitch / roll", Vector2(741, 458), 14, SOFT)
	for x in [249, 484, 719]:
		panel(layer, Rect2(x, 467, 1, 46), RULE)
	drive_value = label(layer, "", Vector2(36, 480), 26, WHITE)
	wheel_value = label(layer, "", Vector2(271, 480), 26, WHITE)
	drop_value = label(layer, "", Vector2(506, 480), 26, WHITE)
	tilt_value = label(layer, "", Vector2(741, 480), 26, WHITE)
