import type { ReactNode } from "react";
import { Pressable, StyleSheet, Text, View } from "react-native";
import { Ionicons } from "@expo/vector-icons";
import { colors, hitTarget, spacing, typography } from "@/theme";

interface ScreenHeaderProps {
  kicker: string;
  title?: string;
  subtitle?: string;
  onBack?: () => void;
  right?: ReactNode;
}

export function ScreenHeader({
  kicker,
  title,
  subtitle,
  onBack,
  right,
}: ScreenHeaderProps) {
  return (
    <View style={styles.wrap}>
      <View style={styles.header}>
        {onBack ? (
          <Pressable
            accessibilityRole="button"
            accessibilityLabel="Go back"
            onPress={onBack}
            hitSlop={8}
            style={({ pressed }) => [
              styles.backButton,
              pressed ? styles.pressed : null,
            ]}
          >
            <Ionicons name="chevron-back" size={22} color={colors.text} />
          </Pressable>
        ) : (
          <View style={styles.spacer} />
        )}
        <Text accessibilityRole="header" style={styles.kicker}>
          {kicker}
        </Text>
        <View style={styles.right}>{right ?? <View style={styles.spacer} />}</View>
      </View>

      {title ? <Text style={styles.title}>{title}</Text> : null}
      {subtitle ? <Text style={styles.subtitle}>{subtitle}</Text> : null}
    </View>
  );
}

const styles = StyleSheet.create({
  wrap: {
    gap: spacing.xs,
  },
  header: {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "space-between",
    gap: spacing.md,
    minHeight: hitTarget,
  },
  kicker: {
    ...typography.kicker,
    color: colors.accent,
    textAlign: "center",
  },
  backButton: {
    width: hitTarget,
    height: hitTarget,
    alignItems: "center",
    justifyContent: "center",
    marginLeft: -spacing.md,
    borderRadius: hitTarget / 2,
  },
  pressed: {
    backgroundColor: colors.surfaceRaised,
  },
  right: {
    minWidth: hitTarget,
    alignItems: "flex-end",
  },
  spacer: {
    width: hitTarget,
  },
  title: {
    ...typography.title,
    color: colors.text,
    letterSpacing: -0.6,
    paddingTop: spacing.sm,
  },
  subtitle: {
    ...typography.body,
    color: colors.textMuted,
  },
});
