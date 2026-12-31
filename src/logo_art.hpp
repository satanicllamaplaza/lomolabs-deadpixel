#pragma once

// Dead Pixel character art derived from deadPixel_logo_reference.png in the
// block/shade style used by terminal UIs (full blocks fade through ▓▒░).
//
// Each row is UTF-8 block glyphs with inline color markers. Markers map to
// standard terminal palette colors (see ui.cpp), so the terminal's own color
// scheme decides the exact shades:
//   {k} black        {d} dim blue     {m} dim white
//   {l} white        {w} bright white {c} bright yellow (cream eyes/mouth)
//   {r} bright red   (LED)
namespace logo_art
{
inline constexpr int width = 46;

inline constexpr const char* rows[] = {
    "        {d}▒▒{m}▓{w}███ {m}▓▓▓{d}▓▒               {w}██{m}▓▓▓      ",
    "       {d}▒{m}▓{w}██████████{m}▓▓▓▓▓▓{d}▒▒{k}▒░░  {m}▓▓ ▓▓▓  {w}█     ",
    "     {d}▒▒{w}███{m}▓{d}▓▓▓{m}▓█████{w}█████████{m}▓{d}▓▒▒▒{k}░{m}▓▓▓ {w}███    ",
    "     {d}▒{w}████{d}▓{k}░{d}▒{m}▓▓{d}▒{k}▒▒░▒{d}▒▓▓{m}▓▓▓{w}█████{m}█▓▓{d}▒▒{k}░░{d}▒▒ {m}▓▓   ",
    "    {d}▒{m}▓{w}███{m}█{k}░{d}▒{m}▓▓▓▓{d}▓▒▒▒▒▒▒{k}▒░░▒▒{d}▒{m}▓▓▓█▓{d}▒{m}▓{w}███{m}█{d}▓▓{k}░   ",
    "    {m}▓{w}████{k}░░{d}▒{m}▓▓{d}▒▒▒▒▒▒▒▒▒{k}▒▒▒▒▒▒░░░░░{d}▒{m}▓▓▓{w}███{m}▓{d}▒{k}░  ",
    "    {m}█{w}███{m}▓{k}░{d}▒▓▒▒▓▒▒▒▒▒▒{k}▒▒▒▒▒▒▒▒▒▒▒▒▒░░░░{w}█{m}▓▓▓▓{k}▒░ ",
    "   {m}▓{w}████{d}▒{k}░{d}▒░{c}██{d}░░░{c}██{d}░░{k}▒▒▒▒▒▒▒▒▒▒▒▒░░░░{m}▓█▓{d}▓{k}▒{d}▓{k}░░ ",
    "  {m}▓▓{w}███{m}▓{k}░▒{d}▒░░{c}██{d}░{c}██{d}░░░{k}▒▒▒▒{d}░{c}██{d}░░░{c}██{d}░░{k}░{d}▒{w}█{m}▓▓{k}░{m}▓{k}░░  ",
    "  {m}▓{w}████{m}▓{k}░{d}▒▒░░░{c}███{d}░░░░{k}▒▒▒▒{d}░░{c}██{d}░{c}██{d}░░░{k}░{m}▓{w}█{m}▓{d}▒▒{m}▓{k}░░  ",
    " {d}▓{m}▓{w}███{m}▓{k}░░▒▒{d}░░{c}██{d}░{c}██{d}░░░{k}▒▒▒▒{d}░░░{c}███{d}░░░░{k}▒{m}█▓▓{k}▒{m}▓{d}▒{k}░   ",
    " {d}▒{m}█{w}███{d}▓{k}░░░░{d}░{c}██{d}░░░{c}██{d}░░{m}█▓▓{k}░{d}░░{c}██{d}░{c}██{d}░░░{m}▓{w}█{m}▓{k}▒{d}▓▓{k}░░   ",
    " {d}▒{m}▓{w}████{m}█{w}██{m}▓▓▓{d}▒▒▒{k}░░░{c}▄▄▄▄▄{k}░{d}░{c}██{d}░░░{c}██{d}░░{w}█{m}▓▓{k}░{m}▓{d}▒{k}░    ",
    "  {d}▒{k}▒{m}▓▓▓{w}██{m}██{w}████████{m}▓▓▓▓{d}▒{k}▒▒░░░░░░░{d}▒{w}█{m}▓▓{d}▒▒▓{k}░░    ",
    "     {k}░░░░{d}▒▒▓▓{m}▓▓▓█{w}███████████{m}▓{d}▒▓▒▒{m}█▓▓{d}▒▒{m}▓{k}░░     ",
    "   {d}▒▒{m}▓{d}▒{k}░{m}▓{d}▒{k}▒{d}▒{k}░▒░░▒░{d}▒{m}▓▓▓▓▓▓{w}██{m}▓▓█{w}█{d}▒{r}██{m}▓{d}▓{k}░{d}▓{k}▒░      ",
    "  {k}▒{m}▓{w}███{m}▓▓{d}▒▒{k}▒░░{d}▒▒▓▒▒▒▒▒▒{k}▒░▒{d}▒{k}▒▒{d}▓▓▓▒▒▒{k}░{d}▒{k}░░▒░     ",
    " {k}░{d}▒{m}█▓██▓{d}▒{m}▓███{w}█{k}▒▒{m}▓▓▓▓▓▓{d}▓▓▒{k}░{d}▒▒{k}▒░░{m}█▓▓{d}▓{k}░{d}▒{m}▓█{w}█{m}▓{d}▒{k}░   ",
    "  {k}░▒░{d}▒▒{k}░{m}▓▓{d}▒▒▒{m}▓{w}█{m}▓{d}▒▒▓▒{m}▓▓{d}▓▒{k}░░{d}▒{k}░{d}▓{w}██{m}▓{k}▒{d}▒▒▒{k}░{m}▓▓█{w}█{m}▓{k}▒░  ",
    "{d}▒▒▒▒▒{k}▒░░{d}▓▒▒▒▒▒{k}▒{w}█{m}▓{k}░░░░░░░░░░{d}▒{w}██{k}░{d}▒▒▒▒{k}▒░▒▒{d}▒▒▒{k}░   ",
    "{d}▒▒▒▒▒▒▒{k}░░{d}▒{k}▒{d}▒▒▒{k}▒░{m}▓{k}░░░░░░░░░░▒{m}▓█{k}░{d}▒▒▒{k}▒░░░░░░{d}▒▒▒▒▒",
};

inline constexpr int row_count =
    static_cast<int>(sizeof(rows) / sizeof(rows[0]));
} // namespace logo_art
