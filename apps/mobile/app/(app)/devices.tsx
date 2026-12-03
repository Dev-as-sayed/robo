import { useEffect, useState } from "react";
import { ActivityIndicator, Alert, Pressable, StyleSheet, Text, View } from "react-native";
import { useRouter } from "expo-router";
import { apiErrorMessage } from "@/api/errors";
import {
  useDevicesQuery,
  useFactoryResetDeviceMutation,
  usePairingCodeMutation,
  useRevokeDeviceMutation,
  useUpdateDeviceMutation,
} from "@/api/devices-api";
import { Button } from "@/components/Button";
import { Card } from "@/components/Card";
import { EmptyState } from "@/components/EmptyState";
import { ErrorBanner } from "@/components/ErrorBanner";
import { ListScreen } from "@/components/ListScreen";
import { ScreenHeader } from "@/components/ScreenHeader";
import { StatusPill, type PillTone } from "@/components/StatusPill";
import { TextField } from "@/components/TextField";
import { clock, relativeTime } from "@/lib/time";
import type { Device, DeviceStatus, PairingCode } from "@/types";
import { colors, hitTarget, spacing } from "@/theme";

const statusLabels: Record<DeviceStatus, string> = {
  ONLINE: "Online",
  OFFLINE: "Offline",
  PENDING: "Waiting for setup",
  REVOKED: "Revoked",
};

const statusTones: Record<DeviceStatus, PillTone> = {
  ONLINE: "success",
  OFFLINE: "muted",
  PENDING: "warning",
  REVOKED: "danger",
};

function PairingPanel() {
  const router = useRouter();
  const [requestCode, { isLoading, error }] = usePairingCodeMutation();
  const [pairing, setPairing] = useState<PairingCode | null>(null);
  const [secondsLeft, setSecondsLeft] = useState("0:00");

  useEffect(() => {
    if (!pairing) return;

    const tick = () =>
      setSecondsLeft(clock(new Date(pairing.expiresAt).getTime() - Date.now()));

    tick();
    const timer = setInterval(tick, 1000);

    return () => clearInterval(timer);
  }, [pairing]);

  const generate = async () => {
    try {
      setPairing(await requestCode().unwrap());
    } catch {
      // The mutation error is rendered below.
    }
  };

  if (!pairing) {
    return (
      <Card title="ADD THE SPEAKER">
        <Text style={styles.pairBody}>
          Put the device in setup mode, then show it a fresh pairing code. The
          code expires in ten minutes.
        </Text>
        {error ? (
          <ErrorBanner
            message={apiErrorMessage(error, "Could not create a pairing code.")}
          />
        ) : null}
        <Button
          label="Scan QR on Robo"
          onPress={() => router.push("/scan-robo")}
          accessibilityHint="Opens the camera to scan the QR code shown on the Robo screen."
        />
        <Button
          label="Set up without QR"
          variant="ghost"
          onPress={() => router.push("/setup-robo")}
          accessibilityHint="Scans for a nearby Robo over Bluetooth without scanning its QR code."
        />
        <Text style={styles.pairBody}>
          The QR only identifies the Robo. Wi-Fi details and the pairing token are
          sent over Bluetooth, then Robo connects to the server.
        </Text>
        <Button
          label="Create pairing code"
          variant="ghost"
          onPress={() => void generate()}
          loading={isLoading}
          accessibilityHint="Generates a ten-minute code to pair a new speaker."
        />
      </Card>
    );
  }

  const expired = new Date(pairing.expiresAt).getTime() <= Date.now();

  return (
    <Card title="SHOW THIS CODE ON THE SPEAKER" tone="accent">
      <Text style={styles.code}>{pairing.code}</Text>
      <Text style={styles.pairBody}>
        {expired
          ? "This code expired. Create a new one."
          : `Expires in ${secondsLeft}. Type it on the device or scan the payload below.`}
      </Text>
      <Text style={styles.payload}>{pairing.qrPayload}</Text>
      <View style={styles.pairActions}>
        <Button
          label="Done"
          variant="ghost"
          onPress={() => setPairing(null)}
          style={styles.flexButton}
        />
        <Button
          label="New code"
          onPress={() => void generate()}
          loading={isLoading}
          style={styles.flexButton}
        />
      </View>
    </Card>
  );
}

function DeviceCard({ device }: { device: Device }) {
  const [updateDevice, { isLoading: isSaving }] = useUpdateDeviceMutation();
  const [revokeDevice, { isLoading: isRevoking }] = useRevokeDeviceMutation();
  const [factoryReset, { isLoading: isResetting }] = useFactoryResetDeviceMutation();
  const [isRenaming, setIsRenaming] = useState(false);
  const [name, setName] = useState(device.name ?? "");
  const [error, setError] = useState<string | null>(null);

  const saveName = async () => {
    const trimmed = name.trim();
    if (trimmed.length === 0) return;

    setError(null);
    try {
      await updateDevice({ id: device.id, name: trimmed }).unwrap();
      setIsRenaming(false);
    } catch (cause) {
      setError(apiErrorMessage(cause, "Could not rename this device."));
    }
  };

  const confirmRevoke = () => {
    Alert.alert("Remove this device?", "It will stop working with your account.", [
      { text: "Cancel", style: "cancel" },
      {
        text: "Remove",
        style: "destructive",
        onPress: () => {
          void revokeDevice(device.id)
            .unwrap()
            .catch(cause =>
              setError(apiErrorMessage(cause, "Could not remove this device."))
            );
        },
      },
    ]);
  };

  const confirmFactoryReset = () => {
    Alert.alert(
      "Factory reset this device?",
      "The speaker forgets its Wi-Fi and pairing. You will need to set it up again.",
      [
        { text: "Cancel", style: "cancel" },
        {
          text: "Factory reset",
          style: "destructive",
          onPress: () => {
            void factoryReset(device.id)
              .unwrap()
              .catch(cause =>
                setError(apiErrorMessage(cause, "Could not reset this device."))
              );
          },
        },
      ]
    );
  };

  const busy = isSaving || isRevoking || isResetting;

  return (
    <Card
      title={device.name ?? device.deviceId}
      right={<StatusPill label={statusLabels[device.status]} tone={statusTones[device.status]} />}
    >
      <Text style={styles.lastSeen}>
        {device.lastSeenAt ? `Seen ${relativeTime(device.lastSeenAt)}` : "Never seen"}
      </Text>
      <Text style={styles.deviceMeta}>
        {device.deviceId}
        {device.firmwareVersion ? ` · fw ${device.firmwareVersion}` : ""}
        {device.locale ? ` · ${device.locale}` : ""}
      </Text>

      {error ? (
        <ErrorBanner message={error} onRetry={() => setError(null)} retryLabel="Dismiss" />
      ) : null}

      {isRenaming ? (
        <View style={styles.renameBlock}>
          <TextField
            label="Device name"
            value={name}
            onChangeText={setName}
            maxLength={100}
            autoFocus
            onSubmitEditing={() => void saveName()}
            returnKeyType="done"
          />
          <View style={styles.renameActions}>
            <Button
              label="Cancel"
              variant="ghost"
              disabled={busy}
              onPress={() => {
                setName(device.name ?? "");
                setIsRenaming(false);
              }}
              style={styles.flexButton}
            />
            <Button
              label="Save"
              loading={isSaving}
              disabled={busy}
              onPress={() => void saveName()}
              style={styles.flexButton}
            />
          </View>
        </View>
      ) : null}

      {device.status !== "REVOKED" ? (
        <View style={styles.cardActions}>
          {!isRenaming ? (
            <Pressable
              accessibilityRole="button"
              accessibilityLabel={`Rename ${device.name ?? device.deviceId}`}
              onPress={() => setIsRenaming(true)}
              disabled={busy}
              style={({ pressed }) => [styles.textButton, pressed ? styles.pressed : null]}
            >
              <Text style={styles.textButtonLabel}>Rename</Text>
            </Pressable>
          ) : null}
          <Pressable
            accessibilityRole="button"
            accessibilityLabel={`Factory reset ${device.name ?? device.deviceId}`}
            onPress={confirmFactoryReset}
            disabled={busy}
            style={({ pressed }) => [styles.textButton, pressed ? styles.pressed : null]}
          >
            <Text style={styles.textButtonLabel}>Factory reset</Text>
          </Pressable>
          <Pressable
            accessibilityRole="button"
            accessibilityLabel={`Remove ${device.name ?? device.deviceId}`}
            onPress={confirmRevoke}
            disabled={busy}
            style={({ pressed }) => [styles.textButton, pressed ? styles.pressed : null]}
          >
            <Text style={[styles.textButtonLabel, styles.danger]}>
              {isRevoking ? "Removing…" : "Remove"}
            </Text>
          </Pressable>
        </View>
      ) : null}
    </Card>
  );
}

export default function DevicesScreen() {
  const router = useRouter();
  const { data: devices, isLoading, isError, error, refetch, isFetching } =
    useDevicesQuery();

  return (
    <ListScreen
      data={devices ?? []}
      keyExtractor={device => device.id}
      renderItem={({ item }) => <DeviceCard device={item} />}
      refreshing={isFetching}
      onRefresh={() => void refetch()}
      ListHeaderComponent={
        <>
          <ScreenHeader kicker="DEVICES" onBack={() => router.back()} />

          {isError ? (
            <ErrorBanner
              message={apiErrorMessage(error, "Could not load your devices.")}
              onRetry={() => void refetch()}
            />
          ) : null}

          <PairingPanel />
        </>
      }
      ListEmptyComponent={
        isLoading ? (
          <View style={styles.loading}>
            <ActivityIndicator color={colors.accent} />
          </View>
        ) : (
          <EmptyState
            icon="hardware-chip-outline"
            title="No devices yet."
            body="The pairing code above starts the setup."
          />
        )
      }
    />
  );
}

const styles = StyleSheet.create({
  pairBody: {
    color: colors.textMuted,
    fontSize: 13,
    lineHeight: 19,
  },
  code: {
    color: colors.accent,
    fontSize: 30,
    fontWeight: "800",
    letterSpacing: 3,
  },
  payload: {
    color: colors.textMuted,
    fontSize: 12,
  },
  pairActions: {
    flexDirection: "row",
    gap: spacing.md,
  },
  flexButton: {
    flex: 1,
  },
  lastSeen: {
    color: colors.textMuted,
    fontSize: 12,
  },
  deviceMeta: {
    color: colors.textMuted,
    fontSize: 12,
    lineHeight: 18,
  },
  renameBlock: {
    gap: spacing.md,
  },
  renameActions: {
    flexDirection: "row",
    gap: spacing.md,
  },
  cardActions: {
    flexDirection: "row",
    flexWrap: "wrap",
    gap: spacing.lg,
    paddingTop: spacing.xs,
  },
  textButton: {
    minHeight: hitTarget,
    justifyContent: "center",
  },
  textButtonLabel: {
    color: colors.accent,
    fontSize: 14,
    fontWeight: "700",
  },
  danger: {
    color: colors.danger,
  },
  loading: {
    minHeight: 120,
    alignItems: "center",
    justifyContent: "center",
  },
  pressed: {
    opacity: 0.7,
  },
});
