extends CharacterBody3D

@export var speed: float = 4.0
@export var gravity: float = 9.8

@onready var anim: AnimationPlayer = $AnimationPlayer

var _attacking: bool = false


func _ready() -> void:
	anim.animation_finished.connect(_on_anim_finished)
	if anim.has_animation("idle"):
		anim.play("idle")


func _physics_process(delta: float) -> void:
	if not is_on_floor():
		velocity.y -= gravity * delta
	else:
		velocity.y = 0.0

	var dir := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	velocity.x = dir.x * speed
	velocity.z = dir.y * speed
	move_and_slide()

	if _attacking:
		return
	var moving := Vector2(velocity.x, velocity.z).length() > 0.1
	var want := "walk" if moving else "idle"
	if anim.has_animation(want) and anim.current_animation != want:
		anim.play(want)


func _unhandled_input(event: InputEvent) -> void:
	if _attacking:
		return
	if event.is_action_pressed("attack") and anim.has_animation("attack"):
		_attacking = true
		anim.play("attack")


func _on_anim_finished(name: StringName) -> void:
	if name == "attack":
		_attacking = false
