$modelname "weapons/laptopgun/v_laptopgun.mdl"
$cdmaterials "models/weapons/laptopgun/"
$surfaceprop "weapon"
$bodygroup "studio"
{
	studio "v_laptopgun_ref.smd"
}
$attachment "muzzle" "muzzle.bone1" 0 0 0 rotate 0 90 0
$attachment "eject" "eject.bone1" 0 0 0 rotate 0 90 0
$sequence "idle" "v_idle.smd" fps 30 rotate -90 loop ACT_VM_IDLE 1
$sequence "draw" "v_draw.smd" fps 30 rotate -90  ACT_VM_DRAW 1
$sequence "fire1" "v_fire1.smd" fps 30 rotate -90 snap ACT_VM_PRIMARYATTACK 1 {
	{ event AE_CL_CREATE_PARTICLE_EFFECT 0 "muzzle_zmg follow_attachment muzzle" }
	{ event 6001 0 "0" }
}
$sequence "holster" "v_holster.smd" fps 30 rotate -90  ACT_VM_HOLSTER 1
$sequence "reload" "v_reload.smd" fps 30 rotate -90  ACT_VM_RELOAD 1
