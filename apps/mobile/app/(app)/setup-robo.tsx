import { useState } from "react";
import { ActivityIndicator, StyleSheet, Text, View } from "react-native";
import { useLocalSearchParams, useRouter } from "expo-router";
import { Button } from "@/components/Button";
import { Card } from "@/components/Card";
import { ErrorBanner } from "@/components/ErrorBanner";
import { Screen } from "@/components/Screen";
import { ScreenHeader } from "@/components/ScreenHeader";
import { TextField } from "@/components/TextField";
import { apiErrorMessage } from "@/api/errors";
import { devicesApi } from "@/api/devices-api";
import { getTokens } from "@/auth/tokens";
import {
  provisionRobo,
  ProvisionError,
  type ProvisionStatus,
} from "@/ble/provisionRobo";
import { useAppDispatch } from "@/store";
import { colors, spacing } from "@/theme";

const statusLabels: Record<string, string> = {
  scanning: "Looking for Robo over Bluetooth…",
  connecting: "Connecting to Robo…",
  reading: "Reading the device ID…",
  pairing: "Registering Robo with your account…",
  writing: "Sending the Wi-Fi details…",
  wifi_connecting: "Robo is joining Wi-Fi…",
  wifi_ok: "Wi-Fi connected. Signing Robo in…",
  ws_ok: "Robo reached the server.",
  saved: "Setup saved on Robo.",
  online: "Setup complete. Robo is online.",
};

function describeStatus(status: ProvisionStatus | null): string {
  if (!status) {
    return "Ready to start.";
  }

  if (status.startsWith("error:")) {
    return "Robo reported a setup error.";
  }

  return statusLabels[status] ?? status;
}

export default function SetupRoboScreen() {
  const router = useRouter();
  const params = useLocalSearchParams<{ deviceId?: string }>();
  const scannedDeviceId =
    typeof params.deviceId === "string" && /^robo-[a-z0-9]{4,32}$/i.test(params.deviceId)
      ? params.deviceId.toLowerCase()
      : "";
  const dispatch = useAppDispatch();
  const [ssid, setSsid] = useState("");
  const [password, setPassword] = useState("");
  const [status, setStatus] = useState<ProvisionStatus | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [done, setDone] = useState(false);

  const start = async () => {
    setError(null);

    if (!ssid.trim()) {
      setError("Enter the Wi-Fi network name.");
      return;
    }

    if (password.length < 8) {
      setError("Wi-Fi passwords are at least 8 characters.");
      return;
    }

    setBusy(true);
    setStatus("scanning");

    try {
      const tokens = await getTokens();

      if (!tokens) {
        setError("Your session expired. Sign in again.");
        return;
      }

      await provisionRobo({
        jwt: tokens.accessToken,
        ssid: ssid.trim(),
        password,
        expectedDeviceId: scannedDeviceId || undefined,
        onStatus: setStatus,
      });

      dispatch(devicesApi.util.invalidateTags(["Devices"]));
      setDone(true);
      setStatus("online");
    } catch (cause) {
      setError(
        cause instanceof ProvisionError
          ? cause.message
          : apiErrorMessage(cause, "Robo setup failed. Try again.")
      );
    } finally {
      setBusy(false);
    }
  };

  return (
    <Screen>
      <ScreenHeader
        kicker="SET UP ROBO"
        onBack={router.canGoBack() ? () => router.back() : undefined}
      />

      <Text style={styles.title}>Pair your speaker</Text>
      <Text style={styles.muted}>
        Scan the QR code on Robo&apos;s screen, then enter your Wi-Fi details.
        Bluetooth is used only while setting up; after that, Robo and your phone
        both talk to the Robo server over the internet.
      </Text>

      {scannedDeviceId ? (
        <Card title="SCANNED ROBO" tone="accent">
          <Text style={styles.scannedId}>{scannedDeviceId}</Text>
          <Button
            label="Scan a different QR"
            variant="ghost"
            onPress={() => router.push("/scan-robo")}
            disabled={busy}
          />
        </Card>
      ) : (
        <Card title="IDENTIFY ROBO">
          <Text style={styles.muted}>
            Scan the QR code shown on Robo&apos;s screen. If the screen is not
            showing a code, you can continue without it.
          </Text>
          <Button
            label="Scan QR on Robo"
            onPress={() => router.push("/scan-robo")}
            disabled={busy}
          />
        </Card>
      )}

      <Card title="BEFORE YOU START">
        <Text style={styles.muted}>• Use a 2.4 GHz Wi-Fi network.</Text>
        <Text style={styles.muted}>• Turn Bluetooth on and allow Nearby devices.</Text>
        <Text style={styles.muted}>• Keep Robo within 2 metres and powered on.</Text>
        <Text style={styles.muted}>
          • Robo advertises Bluetooth only while it is unpaired. To force setup,
          hold the Study button while powering it on.
        </Text>
      </Card>

      {error ? <ErrorBanner message={error} /> : null}

      {done ? (
        <Card title="ROBO IS READY" tone="accent">
          <Text style={styles.muted}>
            The speaker is paired, connected to Wi-Fi and signed in. It will
            appear as online in your device list.
          </Text>
          <Button label="Open device list" onPress={() => router.replace("/devices")} />
        </Card>
      ) : (
        <Card title="WI-FI DETAILS">
          <TextField
            label="Wi-Fi network"
            value={ssid}
            onChangeText={setSsid}
            placeholder="Home Wi-Fi"
            autoCapitalize="none"
            autoCorrect={false}
            editable={!busy}
            maxLength={32}
          />
          <TextField
            label="Wi-Fi password"
            value={password}
            onChangeText={setPassword}
            placeholder="At least 8 characters"
            autoCapitalize="none"
            autoCorrect={false}
            secureTextEntry
            editable={!busy}
            maxLength={63}
            hint="Robo only supports 2.4 GHz networks."
          />

          <View style={styles.statusRow}>
            {busy ? <ActivityIndicator color={colors.accent} size="small" /> : null}
            <Text
              accessibilityLiveRegion="polite"
              style={[styles.status, busy ? styles.statusActive : null]}
            >
              {describeStatus(status)}
            </Text>
          </View>

          <Button
            label={busy ? "Setting up…" : "Start setup"}
            onPress={() => void start()}
            loading={busy}
            disabled={busy}
          />
        </Card>
      )}

      <Text style={styles.footnote}>
        The QR identifies the speaker. Bluetooth carries the Wi-Fi details and
        token. This does not work in Expo Go.
      </Text>
    </Screen>
  );
}

const styles = StyleSheet.create({
  title: {
    color: colors.text,
    fontSize: 26,
    fontWeight: "800",
    letterSpacing: -0.4,
  },
  muted: {
    color: colors.textMuted,
    fontSize: 14,
    lineHeight: 21,
  },
  scannedId: {
    color: colors.accent,
    fontSize: 16,
    fontWeight: "700",
    letterSpacing: 0.4,
  },
  statusRow: {
    flexDirection: "row",
    alignItems: "center",
    gap: spacing.sm,
    minHeight: 32,
  },
  status: {
    flex: 1,
    color: colors.textMuted,
    fontSize: 13,
    lineHeight: 19,
  },
  statusActive: {
    color: colors.text,
    fontWeight: "600",
  },
  footnote: {
    color: colors.textMuted,
    fontSize: 12,
    lineHeight: 17,
    textAlign: "center",
  },
});
