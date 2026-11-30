export const colors = {
  background: "#07111F",
  surface: "#101D2E",
  surfaceRaised: "#16263B",
  border: "#22344A",
  borderStrong: "#2E445E",
  text: "#F5F7FA",
  textMuted: "#93A4B8",
  accent: "#7CE3B1",
  accentStrong: "#37C98B",
  accentInk: "#042116",
  accentSoft: "rgba(124, 227, 177, 0.12)",
  accentBorder: "rgba(124, 227, 177, 0.34)",
  warning: "#F2C46D",
  warningSoft: "rgba(242, 196, 109, 0.12)",
  warningBorder: "rgba(242, 196, 109, 0.36)",
  danger: "#FF7A7A",
  dangerSoft: "rgba(255, 122, 122, 0.10)",
  dangerBorder: "rgba(255, 122, 122, 0.38)",
  scrim: "rgba(7, 17, 31, 0.72)",
};

export const spacing = {
  xs: 4,
  sm: 8,
  md: 12,
  lg: 16,
  xl: 24,
  xxl: 32,
};

export const radii = {
  sm: 10,
  md: 16,
  lg: 24,
  pill: 999,
};

/** Minimum touch target recommended by Apple HIG and Material. */
export const hitTarget = 44;

export const typography = {
  hero: { fontSize: 36, lineHeight: 42, fontWeight: "800" as const },
  title: { fontSize: 30, lineHeight: 36, fontWeight: "800" as const },
  heading: { fontSize: 18, lineHeight: 24, fontWeight: "800" as const },
  body: { fontSize: 16, lineHeight: 23, fontWeight: "400" as const },
  small: { fontSize: 14, lineHeight: 20, fontWeight: "400" as const },
  caption: { fontSize: 12, lineHeight: 17, fontWeight: "500" as const },
  kicker: {
    fontSize: 12,
    lineHeight: 16,
    fontWeight: "700" as const,
    letterSpacing: 1.8,
  },
};
