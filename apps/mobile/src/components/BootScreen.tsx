import { useEffect, useRef } from "react";
import {
  ActivityIndicator,
  Animated,
  Image,
  StyleSheet,
  Text,
  View,
} from "react-native";
import { colors, spacing, typography } from "@/theme";

interface BootScreenProps {
  message?: string;
}

/**
 * Branded cold-start screen. Shown while the session is restored and until the
 * native splash has handed off, so the first frame is never a bare spinner.
 */
export function BootScreen({ message = "Getting things ready" }: BootScreenProps) {
  const pulse = useRef(new Animated.Value(0.55)).current;
  const rise = useRef(new Animated.Value(12)).current;

  useEffect(() => {
    const loop = Animated.loop(
      Animated.sequence([
        Animated.timing(pulse, {
          toValue: 1,
          duration: 900,
          useNativeDriver: true,
        }),
        Animated.timing(pulse, {
          toValue: 0.55,
          duration: 900,
          useNativeDriver: true,
        }),
      ])
    );
    loop.start();

    Animated.timing(rise, {
      toValue: 0,
      duration: 420,
      useNativeDriver: true,
    }).start();

    return () => loop.stop();
  }, [pulse, rise]);

  return (
    <View style={styles.screen}>
      <View style={styles.glow} />

      <Animated.View
        style={[styles.mark, { opacity: pulse, transform: [{ translateY: rise }] }]}
      >
        <Image
          accessibilityIgnoresInvertColors
          source={require("../../assets/splash-icon.png")}
          style={styles.logo}
        />
      </Animated.View>

      <View style={styles.copy}>
        <Text accessibilityRole="header" style={styles.wordmark}>
          Robo
        </Text>
        <Text style={styles.tagline}>Your day, handled.</Text>
      </View>

      <View style={styles.status}>
        <ActivityIndicator color={colors.accent} />
        <Text accessibilityLiveRegion="polite" style={styles.statusText}>
          {message}…
        </Text>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: {
    flex: 1,
    alignItems: "center",
    justifyContent: "center",
    backgroundColor: colors.background,
    padding: spacing.xl,
  },
  glow: {
    position: "absolute",
    width: 320,
    height: 320,
    borderRadius: 160,
    backgroundColor: colors.accentSoft,
    opacity: 0.7,
  },
  mark: {
    alignItems: "center",
    justifyContent: "center",
  },
  logo: {
    width: 148,
    height: 148,
  },
  copy: {
    alignItems: "center",
    gap: spacing.xs,
    paddingTop: spacing.md,
  },
  wordmark: {
    color: colors.text,
    fontSize: 36,
    fontWeight: "800",
    letterSpacing: -0.8,
  },
  tagline: {
    ...typography.small,
    color: colors.textMuted,
  },
  status: {
    position: "absolute",
    bottom: 64,
    flexDirection: "row",
    alignItems: "center",
    gap: spacing.sm,
  },
  statusText: {
    ...typography.caption,
    color: colors.textMuted,
  },
});
