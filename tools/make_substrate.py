#!/usr/bin/env python3
#! RmlUi has no CSS variables, so substrate.rcss spells out the tokens of substrateui.com/r/theme-substrate.json and the .cn-* component rules of substrateui.com/r/base.json for every class that shadcn.rcss styles.
import math
import re
from pathlib import Path
from string import Template

STYLES = Path(__file__).resolve().parent.parent / "ui/UI/RmlKit/Styles"
LIGHT_SECTION = "@media (theme: light) {"


def oklch(lightness: float, chroma: float = 0.0, hue: float = 0.0) -> str:
    a = chroma * math.cos(math.radians(hue))
    b = chroma * math.sin(math.radians(hue))
    l_ = (lightness + 0.3963377774 * a + 0.2158037573 * b) ** 3
    m_ = (lightness - 0.1055613458 * a - 0.0638541728 * b) ** 3
    s_ = (lightness - 0.0894841775 * a - 1.2914855480 * b) ** 3
    linear = (
        4.0767416621 * l_ - 3.3077115913 * m_ + 0.2309699292 * s_,
        -1.2684380046 * l_ + 2.6097574011 * m_ - 0.3413193965 * s_,
        -0.0041960863 * l_ - 0.7034186147 * m_ + 1.7076147010 * s_,
    )

    def encode(channel: float) -> int:
        channel = min(max(channel, 0.0), 1.0)
        srgb = 12.92 * channel if channel <= 0.0031308 else 1.055 * channel ** (1 / 2.4) - 0.055
        return round(srgb * 255)

    return "#" + "".join(f"{encode(channel):02x}" for channel in linear)


def alpha(color: str, amount: float) -> str:
    return color[:7] + f"{round(amount * 255):02x}"


#! color-mix(in oklab, color p%, ground) for a grey ground of lightness g is a straight blend of L, and of C toward zero.
def tint(color: tuple[float, float, float], amount: float, ground: float) -> str:
    lightness, chroma, hue = color
    return oklch(lightness * amount + ground * (1 - amount), chroma * amount, hue)


SUCCESS = {"dark": (0.78, 0.16, 152), "light": (0.5, 0.16, 152)}
WARNING = {"dark": (0.8, 0.16, 85), "light": (0.52, 0.16, 85)}
INFO = {"dark": (0.78, 0.15, 260), "light": (0.5, 0.15, 260)}
DESTRUCTIVE = {"dark": (0.704, 0.191, 22.216), "light": (0.577, 0.245, 27.325)}


def tokens(mode: str) -> dict[str, str]:
    dark = mode == "dark"
    ground = 0.0 if dark else 1.0
    t = {
        "bg": oklch(0) if dark else oklch(1),
        "fg": oklch(0.985) if dark else oklch(0.145),
        "card": oklch(0.17) if dark else oklch(1),
        "popover": oklch(0.21) if dark else oklch(1),
        "primary": oklch(0.922) if dark else oklch(0.205),
        "primary_fg": oklch(0.17) if dark else oklch(0.985),
        "secondary": oklch(0.21) if dark else oklch(0.97),
        "muted": oklch(0.21) if dark else oklch(0.97),
        #! Light muted text is darker than shadcn's, so it has the contrast of the dark theme's muted text on black.
        "muted_fg": oklch(0.708) if dark else oklch(0.439),
        "accent": oklch(0.371) if dark else oklch(0.97),
        "destructive": oklch(*DESTRUCTIVE[mode]),
        "border": "#ffffff14" if dark else oklch(0.922),
        "input": "#ffffff1f" if dark else oklch(0.922),
        "ring": oklch(0.556) if dark else oklch(0.708),
        "surface": oklch(0.13) if dark else oklch(0.98),
        "sidebar": oklch(0.205) if dark else oklch(0.985),
        "sidebar_accent": oklch(0.269) if dark else oklch(0.97),
        "well": oklch(0.198) if dark else oklch(0.958),
        "bevel": "#000000cc" if dark else alpha(oklch(0.145), 0.06),
        "success": oklch(*SUCCESS[mode]),
        "warning": oklch(*WARNING[mode]),
        "info": oklch(*INFO[mode]),
        "success_fg": oklch(0.845, 0.143, 164.978) if dark else oklch(0.432, 0.095, 166.913),
        "warning_fg": oklch(0.905, 0.182, 98.111) if dark else oklch(0.476, 0.114, 61.907),
        "info_fg": oklch(0.811, 0.111, 293.571) if dark else oklch(0.432, 0.232, 292.759),
        "danger_fg": oklch(0.808, 0.114, 19.571) if dark else oklch(0.444, 0.177, 26.899),
        "success_tint": tint(SUCCESS[mode], 0.18 if dark else 0.1, ground),
        "success_tint_border": tint(SUCCESS[mode], 0.35 if dark else 0.3, ground),
        "warning_tint": tint(WARNING[mode], 0.2 if dark else 0.12, ground),
        "warning_tint_border": tint(WARNING[mode], 0.37 if dark else 0.32, ground),
        "info_tint": tint(INFO[mode], 0.18 if dark else 0.1, ground),
        "info_tint_border": tint(INFO[mode], 0.35 if dark else 0.3, ground),
        "danger_tint": tint(DESTRUCTIVE[mode], 0.18 if dark else 0.1, ground),
        "danger_tint_border": tint(DESTRUCTIVE[mode], 0.35 if dark else 0.3, ground),
    }
    t["fg10"] = alpha(t["fg"], 0.1)
    t["ring50"] = alpha(t["ring"], 0.5)
    t["muted50"] = alpha(t["muted"], 0.5)
    t["primary80"] = alpha(t["primary"], 0.8)
    t["secondary80"] = alpha(t["secondary"], 0.8)
    t["muted_fg50"] = alpha(t["muted_fg"], 0.5)
    t["input_bg"] = alpha("#ffffff", 0.12 * 0.3) if dark else "transparent"
    t["outline_bg"] = alpha("#ffffff", 0.12 * 0.3) if dark else t["bg"]
    t["outline_hover"] = alpha("#ffffff", 0.12 * 0.5) if dark else t["muted"]
    t["ghost_hover"] = t["muted50"] if dark else t["muted"]
    t["tab_on_bg"] = t["input_bg"] if dark else t["bg"]
    t["tab_on_border"] = t["input"] if dark else "transparent"
    t["switch_off"] = alpha("#ffffff", 0.12 * 0.8) if dark else t["input"]
    t["knob_off"] = t["fg"] if dark else t["bg"]
    t["knob_on"] = t["primary_fg"] if dark else t["bg"]
    t["tint_bg"] = "33" if dark else "1a"
    t["tint_hover"] = "4d" if dark else "33"
    t["danger_bg"] = alpha(t["destructive"], 0.2 if dark else 0.1)
    t["danger_hover"] = alpha(t["destructive"], 0.3 if dark else 0.2)
    t["danger_border"] = alpha(t["destructive"], 0.5) if dark else t["destructive"]
    t["danger_ring"] = alpha(t["destructive"], 0.4 if dark else 0.2)
    t["danger_text"] = alpha(t["destructive"], 0.9)
    t["scrim"] = "#0000001a"
    t["tip_kbd"] = alpha(t["bg"], 0.1 if dark else 0.2)
    t["focus"] = f"{t['ring50']} 0 0 0 3dp"
    t["error_ring"] = f"{t['danger_ring']} 0 0 0 3dp"
    t["pressed"] = f"{t['bevel']} 0 1dp 2dp 0 inset"
    for name in ("success", "warning", "info"):
        t[f"{name}_bg"] = t[name] + t["tint_bg"]
    t["danger_badge"] = t["destructive"] + t["tint_bg"]
    return t


#! The Tailwind v4 shadows that Substrate keeps.
SHADOWS = {
    "shadow_xs": "#0000000d 0 1dp 2dp 0",
    "shadow_sm": "#0000001a 0 1dp 3dp 0, #0000001a 0 1dp 2dp -1dp",
    "shadow_md": "#0000001a 0 4dp 6dp -1dp, #0000001a 0 2dp 4dp -2dp",
    "shadow_lg": "#0000001a 0 10dp 15dp -3dp, #0000001a 0 4dp 6dp -4dp",
}

#! What each colour of shadcn.rcss stands for, so the rest of the sheet takes the Substrate value of the same token.
NEUTRAL = {
    "dark": {
        "#0a0a0a": "bg",
        "#fafafa": "fg",
        "#171717": "card",
        "#262626": "muted",
        "#404040": "accent",
        "#e5e5e5": "primary",
        "#a1a1a1": "muted_fg",
        "#737373": "ring",
        "#525252": "accent",
        "#ff6467": "destructive",
        "#e7000b": "destructive",
        "#4ade80": "success",
        "#facc15": "warning",
        "#f59e0b": "warning",
        "#60a5fa": "info",
        "#172554": "info_tint",
    },
    "light": {
        "#ffffff": "bg",
        "#0a0a0a": "fg",
        "#171717": "primary",
        "#f5f5f5": "muted",
        "#e5e5e5": "border",
        "#d4d4d4": "border",
        "#a1a1a1": "ring",
        "#737373": "muted_fg",
        "#fafafa": "primary_fg",
        "#e7000b": "destructive",
        "#16a34a": "success",
        "#15803d": "success_fg",
        "#d97706": "warning",
        "#a16207": "warning_fg",
        "#facc15": "warning",
        "#2563eb": "info",
        "#dbeafe": "info_tint",
    },
}

#! The white overlays of shadcn dark are its border and input tokens and their fractions.
WHITE = {"#ffffff1a": "border", "#ffffff26": "input", "#ffffff0b": "input_bg", "#ffffff13": "outline_hover"}

#! The Substrate rules, from the .cn-* classes and the shadcn components they build on, written once for both themes.
COMPONENTS = """
body { font-family: Inter; color: $fg; background-color: $bg; font-size: 14dp; line-height: 1.43; }

scrollbarvertical { width: 10dp; }
scrollbarhorizontal { height: 10dp; }
scrollbarvertical sliderbar { width: 8dp; margin-left: 1dp; border-radius: 4dp; background-color: $border; }
scrollbarvertical sliderbar:hover { background-color: $input; }
scrollbarhorizontal sliderbar { height: 8dp; margin-top: 1dp; border-radius: 4dp; background-color: $border; }

.title-button:hover { background-color: $ghost_hover; }
.title-button.close:hover { background-color: $destructive; }

.crumb-detail, .mono, .input-field.mono, .input-value.mono, .segment-count, .tab-count, .category-count, .panel-count, .group-count, .content-meta, .section-value, .video-badge, .video-clock, .export-count, .collapsible-row { font-family: "JetBrains Mono"; }
.status-mono, .status-right, .stat-value, .stat-delta { font-family: Inter; }

.display, .page-title, .prose h1, .prose h2 { font-family: "Space Grotesk"; font-weight: bold; }
.page-title { letter-spacing: -0.75dp; }
.drawer-goal { font-family: "Space Grotesk"; }

.title-section, .title-card, .content-title, .option-title, .step-title, .banner-title, .group-name, .settings-nav-title, .micro { font-weight: 500; }
.empty-title { font-size: 18dp; font-weight: 500; letter-spacing: -0.45dp; }

.text-success { color: $success; }
.text-warning { color: $warning; }
.text-danger { color: $destructive; }
.text-info { color: $info; }

.button { border-color: $input; border-radius: 4dp; background-color: $outline_bg; color: $fg; height: 36dp; padding: 0 10dp; gap: 6dp; font-size: 14dp; font-weight: 500; box-shadow: $shadow_xs; }
.button svg { image-color: $fg; }
.button:hover { background-color: $outline_hover; }
.button:focus-visible { border-color: $ring; box-shadow: $focus; }
.button:active { transform: translateY(1dp); }
.button.primary { background-color: $primary; border-color: $primary; color: $primary_fg; box-shadow: none; }
.button.primary svg { image-color: $primary_fg; }
.button.primary:hover { background-color: $primary80; border-color: $primary80; }
.button.secondary { background-color: $secondary; border-color: $secondary; color: $fg; box-shadow: none; }
.button.secondary:hover { background-color: $secondary80; border-color: $secondary80; }
.button.ghost { background-color: transparent; border-color: transparent; box-shadow: none; }
.button.ghost:hover { background-color: $ghost_hover; }
.button.danger { color: $destructive; background-color: $danger_bg; border-color: transparent; box-shadow: none; }
.button.danger svg { image-color: $destructive; }
.button.danger:hover { background-color: $danger_hover; }
.button.danger:focus-visible { border-color: $danger_ring; box-shadow: $error_ring; }
.button.link { color: $primary; }
.button.small { height: 28dp; padding: 0 8dp; font-size: 12dp; gap: 4dp; }
.button.small:active { transform: translateY(0.5dp); }
.button.large { height: 44dp; padding: 0 12dp; font-size: 16dp; gap: 8dp; }
.button.icon { width: 36dp; padding: 0; }

.icon-button { border-radius: 4dp; }
.icon-button:hover { background-color: $ghost_hover; }
.icon-button:active { background-color: $muted; transform: translateY(0.5dp); }
.icon-button:focus-visible { border-color: $ring; box-shadow: $focus; }
.icon-button.secondary { background-color: $outline_bg; border-color: $input; }
.icon-button.secondary:hover { background-color: $outline_hover; }
.icon-button.secondary.disabled:hover { background-color: $outline_bg; }
.icon-button.on { background-color: $primary; border-color: $primary; }
.icon-button.on svg { image-color: $primary_fg; }

.badge { border-radius: 4dp; background-color: $secondary; color: $fg; height: 20dp; padding: 2dp 8dp; font-size: 12dp; font-weight: 500; line-height: 14dp; border-width: 1dp; border-color: transparent; box-sizing: border-box; }
.badge.success { background-color: $success_bg; color: $success_fg; }
.badge.warning { background-color: $warning_bg; color: $warning_fg; }
.badge.danger { background-color: $danger_badge; color: $danger_fg; }
.badge.danger-solid { background-color: $danger_badge; color: $danger_fg; }
.badge.info { background-color: $info_bg; color: $info_fg; }
.badge.new { background-color: $info_bg; color: $info_fg; }
.badge.solid { background-color: $primary; color: $primary_fg; }
.badge.outline { padding: 2dp 8dp; border-color: $border; background-color: transparent; color: $fg; }

.kbd { background-color: $muted; color: $muted_fg; border-radius: 2dp; font-family: Inter; height: 20dp; min-width: 20dp; line-height: 20dp; padding: 0 4dp; border-width: 0; font-size: 12dp; font-weight: 500; }
.tooltip .kbd { background-color: $tip_kbd; color: $bg; }

.status-dot.online { background-color: $success; }
.status-dot.busy { background-color: $warning; }
.status-dot.error { background-color: $destructive; }
.status-dot.info { background-color: $info; }

.progress { border-radius: 3dp; background-color: $muted; height: 6dp; }
.progress-fill { border-radius: 3dp; background-color: $primary; height: 6dp; }
.progress-fill.info { background-color: $info; }
.progress-fill.success { background-color: $success; }
.progress-fill.danger { background-color: $destructive; }
progress { height: 6dp; border-radius: 3dp; background-color: $muted; }
progress fill { border-radius: 3dp; background-color: $primary; }

input[type=checkbox] { border-color: $input; border-radius: 4dp; background-color: $input_bg; box-shadow: $shadow_xs; }
input[type=checkbox]:hover { border-color: $input; }
input[type=checkbox]:disabled { border-color: $input; }
input[type=checkbox]:checked { background-color: $primary; border-color: $primary; image-color: $primary_fg; }
input[type=checkbox]:focus-visible { border-color: $ring; box-shadow: $focus; }
input[type=radio] { border-color: $input; border-radius: 8dp; background-color: $input_bg; box-shadow: $shadow_xs; }
input[type=radio]:hover { border-color: $input; }
input[type=radio]:checked { border-color: $primary; background-color: $primary_fg; box-shadow: $primary 0 0 0 3dp inset; }
input[type=radio]:focus-visible { border-color: $ring; box-shadow: $focus; }

.toggle input { image-color: $switch_off; }
.toggle input:hover { image-color: $switch_off; }
.toggle input:checked { image-color: $primary; }
.toggle input:checked:hover { image-color: $primary; }
.toggle input:focus-visible { box-shadow: $focus; }
.toggle-knob { image-color: $knob_off; }
.toggle input:checked + .toggle-knob { image-color: $knob_on; }

input[type=range] slidertrack { height: 6dp; margin-top: 5dp; border-radius: 3dp; background-color: $muted; }
input[type=range] sliderprogress { height: 6dp; border-radius: 3dp; background-color: $primary; }
input[type=range] sliderbar { border-color: $primary; background-color: #ffffff; box-shadow: $shadow_sm; }
input[type=range]:hover sliderbar, input[type=range]:focus-visible sliderbar { box-shadow: $ring50 0 0 0 4dp; }

.input { border-color: $input; border-radius: 4dp; background-color: $input_bg; color: $fg; padding: 0 10dp; height: 36dp; font-size: 14dp; box-shadow: $shadow_xs; }
.input:hover { border-color: $input; }
.input:focus, .input.focus { border-color: $ring; box-shadow: $focus; }
.input.error { border-color: $danger_border; box-shadow: $error_ring; }
.input.disabled { background-color: $input_bg; color: $muted_fg; }
input.input { padding: 7dp 10dp; }
textarea.input { height: 72dp; padding: 8dp 10dp; }
.input-trailing { border-radius: 2dp; background-color: $muted; color: $muted_fg; }
.input-trailing:hover { background-color: $accent; }
input selection, textarea selection { background-color: $primary; color: $primary_fg; }

select selectarrow { image-color: $muted_fg; margin: 10dp 8dp 0 0; }
select selectbox { border-color: $fg10; border-radius: 4dp; background-color: $popover; box-shadow: $shadow_md; padding: 4dp; }
select selectbox option { border-radius: 2dp; color: $fg; padding: 6dp 32dp 6dp 8dp; }
select selectbox option:hover { background-color: $accent; color: $fg; }
select selectbox option:checked { color: $fg; font-weight: 500; }

.segment { background-color: $muted; border-color: transparent; border-radius: 6dp; padding: 3dp; }
.segment-item { border-radius: 4dp; color: $muted_fg; border-color: transparent; padding: 0 8dp; font-size: 14dp; }
.segment-item:hover { background-color: transparent; color: $fg; }
.segment-item.on { background-color: $tab_on_bg; color: $fg; border-color: $tab_on_border; box-shadow: $shadow_sm; }
.segment.small .segment-item { font-size: 12dp; }
.segment.levels .segment-count { border-radius: 2dp; background-color: $border; font-family: Inter; }
.segment.levels .segment-item.on .segment-count { background-color: $input; color: $fg; }

tabset tabs { padding: 3dp; border-radius: 6dp; background-color: $muted; }
tabset tab { border-radius: 4dp; border-color: transparent; color: $muted_fg; }
tabset tab:hover { color: $fg; }
tabset tab:selected { border-color: $tab_on_border; background-color: $tab_on_bg; color: $fg; box-shadow: $shadow_sm; }

.tab.on { border-bottom-color: $primary; color: $fg; }

.nav-item { border-radius: 4dp; font-weight: 500; }
.nav-item:hover { background-color: $sidebar_accent; }
.nav-item.active { background-color: $sidebar_accent; color: $fg; }

.category-item { border-radius: 4dp; color: $muted_fg; height: 28dp; padding: 0 8dp; font-size: 13dp; }
.category-item svg { image-color: $muted_fg; }
.category-item:hover { background-color: $sidebar_accent; color: $fg; }
.category-item.active { background-color: $sidebar_accent; color: $fg; font-weight: 500; }
.sidebar-heading { font-size: 12dp; font-weight: 600; letter-spacing: 0.6dp; }

.stat { border-color: $fg10; border-radius: 8dp; background-color: $card; box-shadow: $shadow_xs; }
.stat-value { font-weight: 500; }
.panel { border-color: $fg10; border-radius: 8dp; background-color: $card; }
.content-list { border-radius: 6dp; }
.option-card { border-radius: 6dp; background-color: $card; }
.option-card.selected { background-color: $muted; border-color: $primary; }
.option-icon { border-radius: 4dp; background-color: $muted; }
.step-index.done { background-color: $success_tint; border-color: $success_tint_border; }
.empty-icon { background-color: $muted; }

.menu { border-color: $fg10; border-radius: 4dp; background-color: $popover; box-shadow: $shadow_md; }
.menu-item { border-radius: 2dp; height: 32dp; padding: 0 8dp; gap: 8dp; font-size: 14dp; }
.menu-item:hover { background-color: $accent; color: $fg; }
.menu-item.danger { color: $destructive; }
.menu-item.danger svg { image-color: $destructive; }
.menu-item.danger:hover { background-color: $danger_bg; }
.menu-item.disabled { opacity: 0.5; }
.menu-item svg { image-color: $muted_fg; }
.menu-separator { border-top-color: $border; }
.menu-label { padding: 6dp 8dp; font-size: 12dp; font-weight: 500; color: $muted_fg; }
.menu-hint { font-size: 12dp; color: $muted_fg; letter-spacing: 1.2dp; }

.toast { border-radius: 16dp; background-color: $popover; border-color: $border; box-shadow: $shadow_lg; }
.toast-title { font-weight: 500; }
.banner { border-color: $warning_tint_border; border-radius: 6dp; background-color: $warning_tint; }
.banner.info { border-color: $info_tint_border; background-color: $info_tint; }

.chips { border-radius: 6dp; background-color: $muted; }
.chip { border-radius: 4dp; font-weight: 500; }
.chip:hover { background-color: $ghost_hover; }
.chip.on { background-color: $well; color: $fg; box-shadow: $pressed; }

.tooltip { border-radius: 4dp; background-color: $fg; color: $bg; padding: 6dp 12dp; font-size: 12dp; line-height: 16dp; border-width: 0; }
.tooltip.floating { color: $bg; }

.export-button { border-radius: 4dp; background-color: $primary; color: $primary_fg; }
.export-button svg, .export-button img, .export-button spinner { image-color: $primary_fg; }
.export-button:hover { background-color: $primary80; }
.export-button.disabled:hover { background-color: $primary; }

.table { border-color: $border; border-radius: 6dp; }
.table-head { height: 40dp; padding: 0 8dp; }
.table-head span { color: $fg; font-size: 14dp; font-weight: 500; }
.table-row { height: 36dp; padding: 0 8dp; border-bottom-color: $border; }
.table-row:hover { background-color: $muted50; }
.table-row.selected { background-color: $muted; }

.logs-body .log-line:hover { background-color: $muted50; }
.logs-body .log-line.selected { background-color: $muted; }

.message-box-scrim { background-color: $scrim; }
.message-box { border-color: $fg10; background-color: $bg; box-shadow: none; border-radius: 8dp; padding: 24dp; }
.message-box .title-card { font-size: 18dp; font-weight: 500; }

.button-group .button:first-child { border-radius: 4dp 0 0 4dp; }
.button-group .button:last-child { border-radius: 0 4dp 4dp 0; }
.button-group.toggles .toggle-item:first-child { border-radius: 4dp 0 0 4dp; }
.button-group.toggles .toggle-item:last-child { border-radius: 0 4dp 4dp 0; }

.card { gap: 24dp; padding: 24dp; border-color: $fg10; border-radius: 8dp; background-color: $card; box-shadow: $shadow_xs; }
.card-header { gap: 4dp; }
.card-title { font-size: 16dp; font-weight: 500; line-height: 24dp; }
.separator { border-top-color: $border; }
.separator.vertical { border-left-color: $border; }
.avatar { background-color: $muted; color: $muted_fg; }
.skeleton { border-radius: 4dp; background-color: $accent; }
.alert { padding: 12dp 16dp; gap: 10dp; border-color: $border; border-radius: 6dp; background-color: $card; }
.alert.danger { border-color: $border; color: $destructive; }
.alert.danger svg { image-color: $destructive; }
.alert.danger .alert-text { color: $danger_text; }
.alert-title { font-weight: 500; }

.toggle-item { gap: 4dp; min-width: 36dp; height: 36dp; padding: 0 8dp; border-radius: 4dp; color: $fg; background-color: transparent; }
.toggle-item svg { image-color: $fg; }
.toggle-item.outline { border-color: $input; box-shadow: $shadow_xs; }
.toggle-item:hover { background-color: $muted; color: $fg; }
.toggle-item.on { background-color: $well; border-color: transparent; color: $fg; box-shadow: $pressed; }
.toggle-item:focus-visible { border-color: $ring; box-shadow: $focus; }

.popover { padding: 16dp; border-color: $fg10; border-radius: 4dp; background-color: $popover; box-shadow: $shadow_md; }
.popover.menu { padding: 4dp; }
.overlay-scrim { background-color: $scrim; }
.dialog { gap: 24dp; width: 448dp; padding: 24dp; border-color: $fg10; border-radius: 8dp; background-color: $bg; box-shadow: none; }
.dialog-header { gap: 8dp; }
.dialog-title { font-size: 14dp; line-height: 14dp; font-weight: 500; }
.dialog-close { right: 16dp; top: 16dp; }
.dialog.command-dialog { background-color: $popover; }
.sheet { gap: 16dp; padding: 16dp; border-color: $border; background-color: $bg; box-shadow: $shadow_lg; }
.sheet.drawer { border-color: $border; border-radius: 8dp 8dp 0 0; }
.drawer-handle { background-color: $muted; }

.accordion-item { border-bottom-color: $border; }
.accordion-trigger { padding: 16dp 0; font-weight: 500; }
.accordion-trigger svg { image-color: $muted_fg; }

.calendar-day { border-radius: 4dp; }
.calendar-day:hover { background-color: $accent; }
.calendar-day.outside { color: $muted_fg50; }
.calendar-day.today { background-color: $accent; color: $fg; }
.calendar-day.selected { background-color: $primary; color: $primary_fg; }

.command { border-radius: 8dp; background-color: $popover; }
.command-search, .command-foot { border-color: $border; }
.command-item { gap: 8dp; height: 32dp; padding: 0 8dp; border-radius: 2dp; }
.command-item:hover { background-color: $muted; }
.command-list .command-item:hover { background-color: transparent; }
.command-list .command-item.active { background-color: $muted; color: $fg; }
.command-heading { font-weight: 500; }

.choice-card { border-color: $border; border-radius: 6dp; }
.choice-card:hover { background-color: $muted50; }
.choice-card.on { border-color: $primary; background-color: $muted50; }

.file-tree { border-radius: 4dp; padding: 4dp 0; }
.file-row { height: 32dp; padding: 0 6dp; border-radius: 2dp; color: $muted_fg; font-size: 13dp; }
.file-row svg { image-color: $muted_fg; margin-right: 4dp; }
.file-row:hover { background-color: $accent; }
.file-row.selected { background-color: $secondary; color: $fg; font-weight: normal; }
.file-row.selected svg { image-color: $fg; }
.file-guide { border-left-color: $border; }
.file-status.m { color: $warning; }
.file-status.u { color: $success; }

.input-group, .tags, .number-field { border-color: $input; border-radius: 4dp; background-color: $input_bg; color: $fg; box-shadow: $shadow_xs; }
.input-group:focus, .tags:focus { border-color: $ring; box-shadow: $focus; }
.otp-slot { border-color: $input; background-color: $input_bg; box-shadow: $shadow_xs; }
.otp-slot:first-child { border-radius: 4dp 0 0 4dp; }
.otp-slot:last-child { border-radius: 0 4dp 4dp 0; }
.otp:focus .otp-slot.active { border-color: $ring; box-shadow: $ring50 0 0 0 3dp; }
.collapsible-row { border-color: $border; border-radius: 4dp; }
.context-area { border-color: $input; border-radius: 6dp; }

.menubar { border-color: $border; border-radius: 4dp; background-color: $bg; box-shadow: $shadow_xs; }
.menubar-trigger { border-radius: 2dp; font-weight: 500; }
.menubar-trigger:hover, .menubar-trigger.on { background-color: $accent; }
.navigation-trigger { border-radius: 4dp; font-weight: 500; }
.navigation-item:hover .navigation-trigger { background-color: $muted; }
.navigation-link { border-radius: 2dp; }
.navigation-link:hover { background-color: $muted; }

.empty { border-radius: 6dp; }
.empty-media { border-radius: 6dp; background-color: $muted; }
.item { border-radius: 6dp; }
.item.outline { border-color: $border; }
.item.muted { background-color: $muted50; }
.item.link:hover { background-color: $muted50; }
.item-media { border-radius: 4dp; border-color: $border; background-color: $muted; }
.scroll-area { border-radius: 6dp; }
.ratio { border-radius: 6dp; background-color: $muted; }
.kanban-column { border-radius: 6dp; background-color: $well; box-shadow: $pressed; }
.kanban-card { border-color: $fg10; border-radius: 6dp; background-color: $card; box-shadow: $shadow_xs; }
.stepper-mark.on { background-color: $primary; color: $primary_fg; }
.stepper-mark svg { image-color: $primary_fg; }
.stepper-line.on { background-color: $primary; }
.timeline-dot { background-color: $accent; }
.timeline-dot.on { background-color: $primary; }
.tag { border-radius: 2dp; background-color: $muted; }
.rating-star svg { image-color: $muted; }
.rating-star.on svg { image-color: $warning; }
.number-step:hover { background-color: $ghost_hover; }
.chat-bubble { border-radius: 6dp; background-color: $muted; }
.mine .chat-bubble { background-color: $primary; color: $primary_fg; }
.sidebar-block { border-color: $border; border-radius: 6dp; }
.sidebar-side { background-color: $sidebar; }
.sidebar-tile { border-radius: 6dp; background-color: $muted50; }

.prose code { border-radius: 4dp; font-family: "JetBrains Mono"; background-color: $muted; }
.prose pre { border-color: $border; border-radius: 6dp; font-family: "JetBrains Mono"; background-color: $surface; }
.prose mark { color: $fg; background-color: $warning_tint; }
.prose th { color: $fg; border-bottom-color: $border; }

.about-person, .about-server { border-radius: 6dp; }
.about-avatar { border-radius: 6dp; }
.about-server-icon { border-radius: 4dp; }
.about-library-column { border-radius: 6dp; }
.step-card { border-radius: 6dp; }

/*! Motion of Substrate: colours move in 120ms and overlays enter in 100ms, on the ease-out of cubic-bezier(0.16, 1, 0.3, 1), which is next to exponential-out in RmlUi. */
.button, .icon-button, .segment-item, .tab, .tabs tab, .calendar-day { transition: background-color border-color color image-color opacity transform 0.12s exponential-out; }
.button svg, .icon-button svg { transition: image-color 0.12s exponential-out; }
.badge, .toggle-item, select { transition: color background-color 0.12s exponential-out; }
.table-row, .content-row { transition: background-color 0.18s exponential-out; }
.toggle input { transition: image-color 0.12s exponential-out; }
.toggle-knob { transition: left 0.12s exponential-out; }
.popover, .tooltip.floating { transition: display 0.1s; animation: 0.1s linear-in-out zoom-out; }
.popover.open, select selectbox:checked, .tooltip.floating.shown { transition: none; animation: 0.1s linear-in-out popover-in; }
.popover.up.open, .tooltip.floating.above.shown { animation: 0.1s linear-in-out popover-up-in; }
.text-menu { animation: 0.1s linear-in-out popover-right-in; }
.overlay-scrim { transition: display 0.1s; animation: 0.1s linear-in-out fade-out; }
.overlay-scrim.open { transition: none; animation: 0.1s linear-in-out fade-in; }
.dialog { transition: display 0.1s; animation: 0.1s linear-in-out zoom-out; }
.dialog.open { transition: none; animation: 0.1s linear-in-out zoom-in; }
.menu-sub:hover > .popover { animation: 0.1s linear-in-out popover-right-in; }
.navigation-item:hover > .popover { animation: 0.1s linear-in-out popover-in; }
"""

#! Only these properties change between the dark and the light theme.
COLOR_PROPERTIES = ("color", "background-color", "border-color", "border-top-color", "border-bottom-color", "border-left-color", "border-right-color", "image-color", "caret-color", "box-shadow", "decorator")


MOTION = {"transition", "animation"}


class Rule:
    def __init__(self, selector: str, body: str, comments: list[str]):
        self.selector = selector
        self.comments = comments
        self.raw = None
        self.declarations: dict[str, str] = {}
        if "{" in body or selector.startswith("@"):
            self.raw = body
            return
        for declaration in body.split(";"):
            if declaration.strip():
                name, value = declaration.split(":", 1)
                self.declarations[name.strip()] = value.strip()

    def render(self, indent: str) -> str:
        lines = [indent + comment for comment in self.comments]
        if self.raw is not None:
            lines.append(f"{indent}{self.selector} {{{self.raw}}}")
        else:
            body = " ".join(f"{name}: {value};" for name, value in self.declarations.items())
            lines.append(f"{indent}{self.selector} {{ {body} }}")
        return "\n".join(lines)


def parse(text: str) -> list[Rule]:
    rules = []
    comments: list[str] = []
    buffer = ""
    for line in text.splitlines():
        stripped = line.strip()
        if not buffer and not stripped:
            continue
        if not buffer and stripped.startswith("/*"):
            comments.append(stripped)
            continue
        buffer += (" " if buffer else "") + stripped
        if buffer.count("{") and buffer.count("{") == buffer.count("}"):
            selector, body = buffer.split("{", 1)
            rules.append(Rule(selector.strip(), body.rsplit("}", 1)[0].strip(), comments))
            comments = []
            buffer = ""
    return rules


def recolor(value: str, mode: str, palette: dict[str, str]) -> str:
    def replace(match: re.Match[str]) -> str:
        color = match.group(0).lower()
        if mode == "dark" and color in WHITE:
            return palette[WHITE[color]]
        base, suffix = color[:7], color[7:]
        if base not in NEUTRAL[mode]:
            return color
        token = palette[NEUTRAL[mode][base]]
        if token == "transparent":
            return token
        return token[:7] + suffix if suffix else token

    return re.sub(r"#[0-9a-fA-F]{6}(?:[0-9a-fA-F]{2})?\b", replace, value)


def substrate(rules: list[Rule], mode: str) -> list[Rule]:
    palette = tokens(mode)
    for rule in rules:
        if rule.raw is not None:
            rule.raw = recolor(rule.raw, mode, palette)
            continue
        for name, value in rule.declarations.items():
            rule.declarations[name] = recolor(value, mode, palette)
    first: dict[str, Rule] = {}
    last: dict[str, Rule] = {}
    for rule in rules:
        if rule.raw is None:
            first.setdefault(rule.selector, rule)
            last[rule.selector] = rule
    components = parse(Template(COMPONENTS).substitute(palette | SHADOWS))
    for component in components:
        declarations = component.declarations
        if mode == "light":
            declarations = {name: value for name, value in declarations.items() if name in COLOR_PROPERTIES}
            if not declarations:
                continue
        #! The motion of a class sits in a later rule of its own, after its look.
        index = last if MOTION.intersection(declarations) else first
        if component.selector in index:
            index[component.selector].declarations.update(declarations)
            if component.comments:
                index[component.selector].comments = component.comments
            continue
        component.declarations = declarations
        if mode == "light":
            component.comments = []
        rules.append(component)
        first.setdefault(component.selector, component)
        last[component.selector] = component
    return rules


def convert(sheet: str) -> str:
    head, light = sheet.split(LIGHT_SECTION, 1)
    light = light.rsplit("}", 1)[0]
    dark_rules = substrate(parse(head), "dark")
    dark_rules[0].comments = ["/*! Substrate UI for RmlKit: the tokens and component rules of substrateui.com, made by tools/make_substrate.py from the classes of shadcn.rcss. */"]
    keyframes = [rule for rule in dark_rules if rule.selector.startswith("@keyframes")]
    others = [rule for rule in dark_rules if not rule.selector.startswith("@keyframes")]
    light_rules = substrate(parse(light), "light")
    dark = "\n\n".join(rule.render("") for rule in others + keyframes)
    light = "\n".join(rule.render("    ") for rule in light_rules)
    return f"{dark}\n\n{LIGHT_SECTION}\n{light}\n}}\n"


def main() -> None:
    sheet = (STYLES / "shadcn.rcss").read_text()
    (STYLES / "substrate.rcss").write_text(convert(sheet))


if __name__ == "__main__":
    main()
