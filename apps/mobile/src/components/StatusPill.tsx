import { StyleSheet, Text, View } from "react-native";
import { colors, radii, spacing } from "@/theme";

const tones = {
  success: colors.accentStrong,
  accent: colors.accent,
  warning: colors.warning,
  danger: colors.danger,
  muted: colors.textMuted,
} as const;

export type PillTone = keyof typeof tones;

export function StatusPill({
  label,
  tone = "muted",
}: {
  label: string;
  tone?: PillTone;
}) {
  const color = tones[tone];

  return (
    <View
      style={[
        styles.pill,
        { borderColor: `${color}66`, backgroundColor: `${color}1A` },
      ]}
    >
      <Text style={[styles.label, { color }]} numberOfLines={1}>
        {label}
      </Text>
    </View>
  );
}

const styles = StyleSheet.create({
  pill: {
    alignSelf: "flex-start",
    borderRadius: radii.pill,
    borderWidth: 1,
    paddingHorizontal: spacing.md,
    paddingVertical: 3,
  },
  label: {
    fontSize: 11,
    fontWeight: "800",
    letterSpacing: 0.4,
  },
});
