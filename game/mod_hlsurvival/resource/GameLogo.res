"Resource/GameLogo.res"
{
	// Main menu logo (materials/vgui/logo/hlsurvival, made by tools/make_ui_assets.py).
	// Shown because gameinfo.txt has "gamelogo 1". offsetX/offsetY move it relative to the menu.
	"GameLogo"
	{
		"ControlName"	"EditablePanel"
		"fieldName"		"GameLogo"
		"xpos"			"0"
		"ypos"			"0"
		"zpos"			"50"
		"wide"			"560"
		"tall"			"140"
		"autoResize"	"1"
		"pinCorner"		"0"
		"visible"		"1"
		"enabled"		"1"
		"offsetX"		"-8"
		"offsetY"		"-40"
	}
	"Logo"
	{
		"ControlName"	"ImagePanel"
		"fieldName"		"Logo"
		"xpos"			"0"
		"ypos"			"0"
		"zpos"			"50"
		"wide"			"560"
		"tall"			"140"
		"visible"		"1"
		"enabled"		"1"
		"image"			"logo/hlsurvival"
		"scaleImage"	"1"
	}
}
