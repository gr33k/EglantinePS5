# EmuHub pause menu review

The Vulkan menu uses the existing four HUD passes and controller state. Touchpad + Options opens the card. Resume and Return to EmuHub are the existing actions. Return requires a separate confirmation after release. No desktop settings window is available in this headless build.

The pixel glyphs use the Press Start 2P font. See the adjacent OFL notice. After a provider upgrade, run `python3 tools/refresh-emuhub-menu-version.py --write` before regenerating the embedded shaders. Check the result without --write. Recompile with glslangValidator -V and validate with spirv-val before linking. Verify all rows, button edges, menu stability over moving gameplay, Cancel, Resume and confirmed Return on a console before release.
