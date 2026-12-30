class_name Sound
extends Node
## Plays the synthesised effects and music from the core plus the announcer clips in res://audio.

const RATE := 44100
const NUM_SFX := 18

var _core: IronCore
var _effects: Array[AudioStreamWAV] = []
var _players: Array[AudioStreamPlayer] = []
var _next := 0
var _voice := AudioStreamPlayer.new()
var _music := AudioStreamPlayer.new()
var _sfx_volume := 1.0


func _init(core: IronCore) -> void:
	_core = core


func _ready() -> void:
	# Effects are rendered once and played as samples: no streaming latency on hits.
	for i in NUM_SFX:
		_core.synth_start(RATE)
		_core.synth_volumes(0.0, 1.0)
		_core.synth_play(i, 1.0)
		_effects.append(_to_wav(_core.synth_render(RATE * 2)))
	for i in 10:
		var player := AudioStreamPlayer.new()
		add_child(player)
		_players.append(player)
	add_child(_voice)
	var stream := AudioStreamGenerator.new()
	stream.mix_rate = RATE
	stream.buffer_length = 0.3
	_music.stream = stream
	add_child(_music)
	_core.synth_start(RATE)
	_music.play()


static func _to_wav(samples: PackedVector2Array) -> AudioStreamWAV:
	var last := samples.size() - 1
	while last > 0 and absf(samples[last].x) < 0.0005:
		last -= 1
	var bytes := PackedByteArray()
	bytes.resize((last + 1) * 2)
	for i in last + 1:
		bytes.encode_s16(i * 2, int(clampf(samples[i].x, -1.0, 1.0) * 32767.0))
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = RATE
	wav.data = bytes
	return wav


func _process(_delta: float) -> void:
	var playback := _music.get_stream_playback() as AudioStreamGeneratorPlayback
	if playback:
		var frames := playback.get_frames_available()
		if frames > 0:
			playback.push_buffer(_core.synth_render(frames))


func sfx(id: int, volume := 1.0) -> void:
	var player := _players[_next]
	_next = (_next + 1) % _players.size()
	player.stream = _effects[id]
	player.volume_linear = volume * _sfx_volume
	player.pitch_scale = randf_range(0.95, 1.05)
	player.play()


func voice(clip: String) -> void:
	var path := "res://audio/%s.wav" % clip
	if ResourceLoader.exists(path):
		_voice.stream = load(path)
		_voice.volume_linear = _sfx_volume
		_voice.play()


func music(track: int) -> void:
	_core.synth_music(track)


func set_volumes(music_volume: float, sfx_volume: float) -> void:
	_sfx_volume = sfx_volume
	_core.synth_volumes(music_volume, sfx_volume)
