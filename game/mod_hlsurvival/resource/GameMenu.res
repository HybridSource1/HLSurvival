"GameMenu"
{
	// Pause menu (in game)
	"1"
	{
		"label" "RESUME"
		"command" "ResumeGame"
		"OnlyInGame" "1"
	}
	"2"
	{
		"label" "PLAYERS"
		"command" "OpenPlayerListDialog"
		"OnlyInGame" "1"
	}
	"3"
	{
		"label" "DISCONNECT"
		"command" "Disconnect"
		"OnlyInGame" "1"
	}
	"4"
	{
		"label" ""
		"command" ""
		"OnlyInGame" "1"
	}
	// Main menu (also listed while paused)
	"5"
	{
		"label" "PLAY SURVIVAL"
		"command" "OpenCreateMultiplayerGameDialog"
	}
	"6"
	{
		"label" "FIND A GAME"
		"command" "OpenServerBrowser"
	}
	"7"
	{
		"label" "OPTIONS"
		"command" "OpenOptionsDialog"
	}
	"8"
	{
		"label" "QUIT"
		"command" "Quit"
	}
}
