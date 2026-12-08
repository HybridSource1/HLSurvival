// HL Survival scheme for the main menu, pause menu, console and other windows.
// Everything not listed here comes from the stock SourceSchemeBase.res.
// To go back to the stock look, delete this file.
#base "SourceSchemeBase.res"

Scheme
{
	Colors
	{
		"SV.Bg"				"18 19 21 245"
		"SV.BgSolid"		"18 19 21 255"
		"SV.BgDeep"			"11 12 13 255"
		"SV.Panel"			"30 31 34 255"
		"SV.PanelHi"		"42 44 48 255"
		"SV.Line"			"54 56 61 255"
		"SV.LineDark"		"8 8 9 255"
		"SV.Text"			"226 228 232 255"
		"SV.TextDim"		"146 150 156 255"
		"SV.TextMute"		"96 99 105 255"
		"SV.White"			"255 255 255 255"
		"SV.Black"			"0 0 0 255"
		"SV.Accent"			"240 140 40 255"
		"SV.AccentSoft"		"240 140 40 110"
		"SV.Blank"			"0 0 0 0"
	}

	BaseSettings
	{
		FgColor							"SV.Text"
		BgColor							"SV.Bg"

		Border.Bright					"SV.Line"
		Border.Dark						"SV.LineDark"
		Border.Selection				"SV.Accent"

		Button.TextColor				"SV.Text"
		Button.BgColor					"SV.Panel"
		Button.ArmedTextColor			"SV.White"
		Button.ArmedBgColor				"SV.PanelHi"
		Button.DepressedTextColor		"SV.White"
		Button.DepressedBgColor			"SV.AccentSoft"
		Button.FocusBorderColor			"SV.Blank"

		CheckButton.TextColor			"SV.Text"
		CheckButton.SelectedTextColor	"SV.White"
		CheckButton.BgColor				"SV.BgDeep"
		CheckButton.HighlightFgColor	"SV.Accent"
		CheckButton.ArmedBgColor		"SV.Blank"
		CheckButton.DepressedBgColor	"SV.Blank"
		CheckButton.Border1				"SV.Line"
		CheckButton.Border2				"SV.Line"
		CheckButton.Check				"SV.Accent"
		CheckButton.DisabledBgColor		"SV.Panel"

		ToggleButton.SelectedTextColor	"SV.Accent"

		ComboBoxButton.ArrowColor		"SV.TextDim"
		ComboBoxButton.ArmedArrowColor	"SV.Accent"
		ComboBoxButton.BgColor			"SV.Blank"
		ComboBoxButton.DisabledBgColor	"SV.Blank"

		RadioButton.TextColor			"SV.Text"
		RadioButton.SelectedTextColor	"SV.Accent"
		RadioButton.ArmedTextColor		"SV.White"

		Frame.BgColor					"SV.Bg"
		Frame.OutOfFocusBgColor			"18 19 21 225"
		FrameGrip.Color1				"SV.Line"
		FrameGrip.Color2				"SV.LineDark"
		FrameTitleButton.FgColor		"SV.TextDim"
		FrameTitleButton.BgColor		"SV.Blank"
		FrameTitleButton.DisabledFgColor	"SV.TextMute"
		FrameTitleButton.DisabledBgColor	"SV.Blank"
		FrameSystemButton.FgColor		"SV.Blank"
		FrameSystemButton.BgColor		"SV.Blank"
		FrameTitleBar.Font				"SurvivalFrameTitle"
		FrameTitleBar.TextColor			"SV.Text"
		FrameTitleBar.BgColor			"SV.Blank"
		FrameTitleBar.DisabledTextColor	"SV.TextDim"
		FrameTitleBar.DisabledBgColor	"SV.Blank"

		Label.TextDullColor				"SV.TextMute"
		Label.TextColor					"SV.Text"
		Label.TextBrightColor			"SV.White"
		Label.SelectedTextColor			"SV.White"
		Label.BgColor					"SV.Blank"
		Label.DisabledFgColor1			"SV.TextMute"
		Label.DisabledFgColor2			"SV.Blank"

		ListPanel.TextColor					"SV.Text"
		ListPanel.TextBgColor				"SV.Blank"
		ListPanel.BgColor					"SV.BgDeep"
		ListPanel.SelectedTextColor			"SV.White"
		ListPanel.SelectedBgColor			"SV.AccentSoft"
		ListPanel.SelectedOutOfFocusBgColor	"SV.PanelHi"
		ListPanel.EmptyListInfoTextColor	"SV.TextDim"

		MainMenu.TextColor				"205 208 212 255"
		MainMenu.ArmedTextColor			"SV.Accent"
		MainMenu.DepressedTextColor		"SV.White"
		MainMenu.MenuItemHeight			"40"
		MainMenu.Inset					"48"
		MainMenu.Backdrop				"8 9 10 215"

		Menu.TextColor					"SV.Text"
		Menu.TextInset					"8"
		Menu.FgColor					"SV.Text"
		Menu.BgColor					"SV.Panel"
		Menu.ArmedFgColor				"SV.White"
		Menu.ArmedBgColor				"SV.AccentSoft"
		Menu.DividerColor				"SV.Line"

		ScrollBarButton.FgColor				"SV.TextDim"
		ScrollBarButton.BgColor				"SV.Panel"
		ScrollBarButton.ArmedFgColor		"SV.Accent"
		ScrollBarButton.ArmedBgColor		"SV.PanelHi"
		ScrollBarButton.DepressedFgColor	"SV.White"
		ScrollBarButton.DepressedBgColor	"SV.PanelHi"
		ScrollBarSlider.BgColor				"SV.BgDeep"
		ScrollBarSlider.FgColor				"SV.PanelHi"

		SectionedListPanel.HeaderTextColor		"SV.TextDim"
		SectionedListPanel.HeaderBgColor		"SV.Blank"
		SectionedListPanel.DividerColor			"SV.Line"
		SectionedListPanel.TextColor			"SV.Text"
		SectionedListPanel.BrightTextColor		"SV.White"
		SectionedListPanel.BgColor				"SV.BgDeep"
		SectionedListPanel.SelectedTextColor	"SV.White"
		SectionedListPanel.SelectedBgColor		"SV.AccentSoft"
		SectionedListPanel.OutOfFocusSelectedTextColor	"SV.White"
		SectionedListPanel.OutOfFocusSelectedBgColor	"SV.PanelHi"

		Slider.NobColor					"SV.Accent"
		Slider.TextColor				"SV.TextDim"
		Slider.TrackColor				"SV.BgDeep"
		Slider.DisabledTextColor1		"SV.TextMute"
		Slider.DisabledTextColor2		"SV.Blank"

		TextEntry.TextColor				"SV.Text"
		TextEntry.BgColor				"SV.BgDeep"
		TextEntry.CursorColor			"SV.Accent"
		TextEntry.DisabledTextColor		"SV.TextMute"
		TextEntry.DisabledBgColor		"SV.Panel"
		TextEntry.SelectedTextColor		"SV.Black"
		TextEntry.SelectedBgColor		"SV.Accent"
		TextEntry.OutOfFocusSelectedBgColor	"SV.PanelHi"
		TextEntry.FocusEdgeColor		"SV.Accent"

		RichText.TextColor				"SV.Text"
		RichText.BgColor				"SV.BgDeep"
		RichText.SelectedTextColor		"SV.Black"
		RichText.SelectedBgColor		"SV.Accent"

		Console.TextColor				"205 208 212 255"
		Console.DevTextColor			"140 144 150 255"

		PropertySheet.TextColor			"SV.TextDim"
		PropertySheet.SelectedTextColor	"SV.White"
		PropertySheet.SelectedBgColor	"SV.Panel"
		PropertySheet.BgColor			"SV.Blank"
		PropertySheet.TransitionEffectTime	"0.15"

		Tooltip.TextColor				"SV.Text"
		Tooltip.BgColor					"SV.PanelHi"

		TreeView.BgColor				"SV.BgDeep"

		WizardSubPanel.BgColor			"SV.Blank"

		Panel.FgColor					"SV.Text"
		Panel.BgColor					"SV.Blank"
	}

	Fonts
	{
		// Main and pause menu items
		"MainMenuFont"
		{
			"1"
			{
				"name"		"Barlow Condensed Medium"
				"tall"		"22"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"480 599"
			}
			"2"
			{
				"name"		"Barlow Condensed Medium"
				"tall"		"24"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"600 767"
			}
			"3"
			{
				"name"		"Barlow Condensed Medium"
				"tall"		"28"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"768 1023"
			}
			"4"
			{
				"name"		"Barlow Condensed Medium"
				"tall"		"32"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"1024 1199"
			}
			"5"
			{
				"name"		"Barlow Condensed Medium"
				"tall"		"38"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"1200 10000"
			}
		}
		// Window titles (console, options, server browser...)
		"SurvivalFrameTitle"
		{
			"1"
			{
				"name"		"Barlow Condensed SemiBold"
				"tall"		"16"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"480 599"
			}
			"2"
			{
				"name"		"Barlow Condensed SemiBold"
				"tall"		"17"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"600 767"
			}
			"3"
			{
				"name"		"Barlow Condensed SemiBold"
				"tall"		"19"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"768 1023"
			}
			"4"
			{
				"name"		"Barlow Condensed SemiBold"
				"tall"		"21"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"1024 1199"
			}
			"5"
			{
				"name"		"Barlow Condensed SemiBold"
				"tall"		"24"
				"weight"	"500"
				"antialias"	"1"
				"yres"		"1200 10000"
			}
		}
	}

	CustomFontFiles
	{
		"40"
		{
			"font"	"resource/fonts/BarlowCondensed-Medium.ttf"
			"name"	"Barlow Condensed Medium"
		}
		"41"
		{
			"font"	"resource/fonts/BarlowCondensed-SemiBold.ttf"
			"name"	"Barlow Condensed SemiBold"
		}
		"42"
		{
			"font"	"resource/fonts/Barlow-Regular.ttf"
			"name"	"Barlow"
		}
		"43"
		{
			"font"	"resource/fonts/Barlow-SemiBold.ttf"
			"name"	"Barlow SemiBold"
		}
	}
}
