import { useState } from "react";
import { StyleSheet, Text, View } from "react-native";
import { CameraView, useCameraPermissions, type BarcodeScanningResult } from "expo-camera";
import { useRouter } from "expo-router";
import { SafeAreaView } from "react-native-safe-area-context";
import { Button } from "@/components/Button";
import { ErrorBanner } from "@/components/ErrorBanner";
import { ScreenHeader } from "@/components/ScreenHeader";
import { colors, radii, spacing } from "@/theme";

const DEVICE_ID_PATTERN = /^robo-[a-z0-9]{4,32}$/i;

export function parseRoboQr(raw: string): string | null {
  const value = raw.trim();

  if (DEVICE_ID_PATTERN.test(value)) {
    return value.toLowerCase();
  }

  try {
    const url = new URL(value);
    const candidate =
      url.searchParams.get("deviceId") ??
      url.searchParams.get("device") ??
      url.pathname.replace(/^\/+/, "");

    if (candidate && DEVICE_ID_PATTERN.test(candidate)) {
      return candidate.toLowerCase();
    }
  } catch {
    // Not a URL and not a bare device ID.
  }

  return null;
}

export default function ScanRoboScreen() {
  const router = useRouter();
  const [permission, requestPermission] = useCameraPermissions();
  const [scanned, setScanned] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const handleScan = (result: BarcodeScanningResult) => {
    if (scanned) {
      return;
    }

    const deviceId = parseRoboQr(result.data);

    if (!deviceId) {
      setScanned(true);
      setError("That QR code is not a Robo setup code. Scan the QR on Robo's screen.");
      return;
    }

    setScanned(true);
    router.replace({ pathname: "/setup-robo", params: { deviceId } });
  };

  const rescan = () => {
    setError(null);
    setScanned(false);
  };

  if (!permission) {
    return (
      <SafeAreaView style={styles.permissionScreen}>
        <ScreenHeader kicker="SCAN QR" onBack={() => router.back()} />
        <Text style={styles.permissionText}>Checking camera permission…</Text>
      </SafeAreaView>
    );
  }

  if (!permission.granted) {
    return (
      <SafeAreaView style={styles.permissionScreen}>
        <ScreenHeader kicker="SCAN QR" onBack={() => router.back()} />
        <Text style={styles.permissionTitle}>Camera access is needed</Text>
        <Text style={styles.permissionText}>
          Robo scans the QR code shown on the speaker screen to identify the
          device before pairing. The camera is not used after setup.
        </Text>
        <Button
          label="Allow camera"
          onPress={() => void requestPermission()}
          style={styles.permissionButton}
        />
      </SafeAreaView>
    );
  }

  return (
    <View style={styles.root}>
      <CameraView
        style={StyleSheet.absoluteFill}
        facing="back"
        barcodeScannerSettings={{ barcodeTypes: ["qr"] }}
        onBarcodeScanned={scanned ? undefined : handleScan}
      />

      <SafeAreaView style={styles.overlay} edges={["top", "bottom"]}>
        <ScreenHeader kicker="SCAN QR" onBack={() => router.back()} />

        <View style={styles.frameWrap} pointerEvents="none">
          <View style={styles.frame} />
        </View>

        <View style={styles.copy}>
          <Text style={styles.instruction}>
            Point the camera at the QR code on Robo&apos;s screen.
          </Text>
          <Text style={styles.hint}>
            Keep Robo close. The QR only identifies the device; pairing happens
            over Bluetooth.
          </Text>

          {error ? <ErrorBanner message={error} /> : null}
          {error ? (
            <Button label="Scan again" variant="ghost" onPress={rescan} />
          ) : null}
        </View>
      </SafeAreaView>
    </View>
  );
}

const styles = StyleSheet.create({
  root: {
    flex: 1,
    backgroundColor: colors.background,
  },
  overlay: {
    ...StyleSheet.absoluteFillObject,
    paddingHorizontal: spacing.xl,
    justifyContent: "space-between",
    paddingBottom: spacing.xl,
  },
  frameWrap: {
    flex: 1,
    alignItems: "center",
    justifyContent: "center",
  },
  frame: {
    width: 230,
    height: 230,
    borderRadius: radii.lg,
    borderWidth: 2,
    borderColor: colors.accent,
    backgroundColor: "rgba(7, 17, 31, 0.08)",
  },
  copy: {
    gap: spacing.md,
    borderRadius: radii.md,
    backgroundColor: "rgba(7, 17, 31, 0.82)",
    padding: spacing.lg,
  },
  instruction: {
    color: colors.text,
    fontSize: 16,
    fontWeight: "700",
    textAlign: "center",
  },
  hint: {
    color: colors.textMuted,
    fontSize: 13,
    lineHeight: 19,
    textAlign: "center",
  },
  permissionScreen: {
    flex: 1,
    backgroundColor: colors.background,
    paddingHorizontal: spacing.xl,
    gap: spacing.lg,
  },
  permissionTitle: {
    color: colors.text,
    fontSize: 24,
    fontWeight: "800",
  },
  permissionText: {
    color: colors.textMuted,
    fontSize: 15,
    lineHeight: 22,
  },
  permissionButton: {
    marginTop: spacing.sm,
  },
});
