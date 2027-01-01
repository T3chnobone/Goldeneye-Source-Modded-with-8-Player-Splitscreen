$modelname "weapons/laptopgun/w_laptopgun.mdl"
$cdmaterials "models/weapons/laptopgun/"
$surfaceprop "weapon"
$bodygroup "studio"
{
	studio "w_laptopgun_ref.smd"
}
$attachment "muzzle" "ValveBiped.Muzzle" 0 0 0 rotate 0 0 0
$attachment "shell" "ValveBiped.ShellEject" 0 0 0 rotate 0 0 0
$sequence "idle" "w_idle.smd" fps 30 rotate -90 loop ACT_IDLE 1
$sequence "attack1" "w_attack1.smd" fps 30 rotate -90  ACT_VM_PRIMARYATTACK 1 {
	{ event AE_CL_CREATE_PARTICLE_EFFECT 0 "muzzle_zmg follow_attachment muzzle" }
	{ event 6001 0 "0" }
}
$collisionmodel "w_laptopgun_phys.smd"
{
	$mass 6
	$inertia 1
	$damping 0
	$rotdamping 0
}
