import { Platform, PermissionsAndroid } from "react-native";
import {
  BleManager,
  State,
  type Characteristic,
  type Device,
  type Subscription,
} from "react-native-ble-plx";
import { Buffer } from "buffer";
import { API_URL } from "@/config";
import type { Device as RoboDevice, PairingCode } from "@/types";

/** Robo setup GATT service. BLE is only used while the speaker is unpaired. */
export const ROBO_BLE_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
const DEVICE_ID_CHARACTERISTIC = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
const CONFIG_CHARACTERISTIC = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";
const STATUS_CHARACTERISTIC = "6e400004-b5a3-f393-e0a9-e50e24dcca9e";

const DEVICE_NAME = "Robo-Setup";
const SCAN_TIMEOUT_MS = 15_000;
const STATUS_TIMEOUT_MS = 45_000;
const ONLINE_TIMEOUT_MS = 30_000;
const CONFIG_CHUNK_BYTES = 180;
const REQUESTED_MTU = 247;

export type ProvisionPhase =
  | "scanning"
  | "connecting"
  | "reading"
  | "pairing"
  | "writing"
  | "wifi_connecting"
  | "wifi_ok"
  | "ws_ok"
  | "saved"
  | "online";

export type ProvisionStatus = ProvisionPhase | `error:${string}`;

export type ProvisionStep =
  | "permissions"
  | "bluetooth"
  | "scan"
  | "connect"
  | "read"
  | "pair"
  | "write"
  | "device"
  | "online";

export class ProvisionError extends Error {
  readonly step: ProvisionStep;

  constructor(step: ProvisionStep, message: string) {
    super(message);
    this.name = "ProvisionError";
    this.step = step;
  }
}

export interface ProvisionRoboOptions {
  /** Access token from the auth store. Never hardcode this. */
  jwt: string;
  ssid: string;
  password: string;
  /** Device ID from the QR code, used to confirm the phone found the right Robo. */
  expectedDeviceId?: string;
  onStatus?: (status: ProvisionStatus) => void;
}

export interface ProvisionRoboResult {
  deviceId: string;
  device: RoboDevice;
}

type ApiEnvelope<T> = {
  success: boolean;
  code: string;
  message?: string;
  data: T;
};

function sleep(ms: number): Promise<void> {
  return new Promise(resolve => setTimeout(resolve, ms));
}

async function readJson<T>(response: Response): Promise<T | null> {
  try {
    return (await response.json()) as T;
  } catch {
    return null;
  }
}

async function postJson<T>(
  path: string,
  body: unknown,
  jwt: string
): Promise<T> {
  let response: Response;

  try {
    response = await fetch(`${API_URL}${path}`, {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        Authorization: `Bearer ${jwt}`,
      },
      body: JSON.stringify(body),
    });
  } catch {
    throw new ProvisionError(
      "pair",
      "Could not reach the Robo server. Check your internet connection."
    );
  }

  const payload = await readJson<ApiEnvelope<T> & { message?: string }>(response);

  if (!response.ok || !payload?.data) {
    if (response.status === 401) {
      throw new ProvisionError("pair", "Your session expired. Sign in again.");
    }

    throw new ProvisionError(
      "pair",
      payload?.message ?? "The Robo server rejected the pairing request."
    );
  }

  return payload.data;
}

async function getDevices(jwt: string): Promise<RoboDevice[]> {
  let response: Response;

  try {
    response = await fetch(`${API_URL}/devices`, {
      headers: { Authorization: `Bearer ${jwt}` },
    });
  } catch {
    throw new ProvisionError(
      "online",
      "Could not check whether the Robo came online."
    );
  }

  const payload = await readJson<ApiEnvelope<{ devices: RoboDevice[] }>>(response);

  if (!response.ok || !payload?.data) {
    throw new ProvisionError("online", "Could not load your devices.");
  }

  return payload.data.devices;
}

/** wss://host for the device gateway, derived from the configured API base. */
export function deviceServerUrl(): string {
  return API_URL.replace(/^https:/, "wss:")
    .replace(/^http:/, "ws:")
    .replace(/\/api\/v1\/?$/, "");
}

async function requestAndroidPermissions(): Promise<void> {
  if (Platform.OS !== "android") {
    return;
  }

  const apiLevel =
    typeof Platform.Version === "number"
      ? Platform.Version
      : Number.parseInt(String(Platform.Version), 10);

  // Android 12+ scans without location. Android 11 and below require it.
  const permissions =
    apiLevel >= 31
      ? [
          PermissionsAndroid.PERMISSIONS.BLUETOOTH_SCAN,
          PermissionsAndroid.PERMISSIONS.BLUETOOTH_CONNECT,
        ]
      : [PermissionsAndroid.PERMISSIONS.ACCESS_FINE_LOCATION];

  const result = await PermissionsAndroid.requestMultiple(permissions);

  const denied = permissions.filter(
    permission => result[permission] !== PermissionsAndroid.RESULTS.GRANTED
  );

  if (denied.length > 0) {
    throw new ProvisionError(
      "permissions",
      "Bluetooth permission is required to set up Robo. Allow Nearby devices and try again."
    );
  }
}

function waitForBluetooth(manager: BleManager): Promise<void> {
  return new Promise((resolve, reject) => {
    let settled = false;
    let subscription: Subscription | null = null;
    let timer: ReturnType<typeof setTimeout> | null = null;

    const finish = (error?: Error) => {
      if (settled) {
        return;
      }
      settled = true;
      if (timer) clearTimeout(timer);
      subscription?.remove();
      if (error) {
        reject(error);
      } else {
        resolve();
      }
    };

    timer = setTimeout(
      () =>
        finish(
          new ProvisionError(
            "bluetooth",
            "Bluetooth did not turn on. Enable it and try again."
          )
        ),
      SCAN_TIMEOUT_MS
    );

    subscription = manager.onStateChange(state => {
      if (state === State.PoweredOn) {
        finish();
      } else if (state === State.Unauthorized) {
        finish(
          new ProvisionError(
            "bluetooth",
            "Bluetooth access is not allowed for Robo. Enable it in system settings."
          )
        );
      } else if (state === State.Unsupported) {
        finish(
          new ProvisionError(
            "bluetooth",
            "This phone does not support Bluetooth Low Energy."
          )
        );
      }
    }, true);

    if (settled) {
      subscription.remove();
    }
  });
}

function scanForRobo(manager: BleManager): Promise<Device> {
  return new Promise((resolve, reject) => {
    let settled = false;

    const timer = setTimeout(() => {
      if (settled) return;
      settled = true;
      manager.stopDeviceScan();
      reject(
        new ProvisionError(
          "scan",
          "Could not find Robo. Put it in setup mode, keep it within 2 metres, and try again."
        )
      );
    }, SCAN_TIMEOUT_MS);

    manager.startDeviceScan(
      [ROBO_BLE_SERVICE],
      { allowDuplicates: false },
      (error, device) => {
        if (settled) {
          return;
        }

        if (error) {
          settled = true;
          clearTimeout(timer);
          manager.stopDeviceScan();
          reject(
            new ProvisionError(
              "scan",
              error.message || "Bluetooth scanning failed."
            )
          );
          return;
        }

        const name = device?.localName ?? device?.name ?? "";
        if (!device || (name !== DEVICE_NAME && !device.serviceUUIDs?.includes(ROBO_BLE_SERVICE))) {
          return;
        }

        settled = true;
        clearTimeout(timer);
        manager.stopDeviceScan();
        resolve(device);
      }
    );
  });
}

function statusErrorMessage(status: string): string {
  switch (status) {
    case "error:json":
      return "Robo could not read the setup data. Try again.";
    case "error:wifi":
      return "Robo could not join that Wi-Fi network. Check the name and password, and use a 2.4 GHz network.";
    case "error:auth":
      return "Robo could not sign in with the new token. Create a new pairing code and try again.";
    default:
      return "Robo reported a setup error. Try again.";
  }
}

export async function provisionRobo({
  jwt,
  ssid,
  password,
  expectedDeviceId,
  onStatus,
}: ProvisionRoboOptions): Promise<ProvisionRoboResult> {
  const report = (status: ProvisionStatus) => {
    onStatus?.(status);
  };

  await requestAndroidPermissions();

  const manager = new BleManager();
  let connected: Device | null = null;
  const monitorRef: { current: Subscription | null } = { current: null };

  try {
    report("scanning");
    await waitForBluetooth(manager);
    const found = await scanForRobo(manager);

    report("connecting");
    connected = await found.connect({ requestMTU: REQUESTED_MTU });
    await connected.requestMTU(REQUESTED_MTU).catch(() => undefined);
    await connected.discoverAllServicesAndCharacteristics();

    report("reading");
    const deviceIdCharacteristic =
      await connected.readCharacteristicForService(
        ROBO_BLE_SERVICE,
        DEVICE_ID_CHARACTERISTIC
      );
    const deviceId = Buffer.from(
      deviceIdCharacteristic.value ?? "",
      "base64"
    )
      .toString("utf8")
      .trim();

    if (!deviceId) {
      throw new ProvisionError(
        "read",
        "Robo did not return a device ID. Restart it and try again."
      );
    }

    if (
      expectedDeviceId &&
      deviceId.toLowerCase() !== expectedDeviceId.toLowerCase()
    ) {
      throw new ProvisionError(
        "read",
        "The QR belongs to a different Robo. Move closer to the scanned Robo and try again."
      );
    }

    report("pairing");
    const pairingCode = await postJson<PairingCode>(
      "/devices/pairing-code",
      {},
      jwt
    );
    const paired = await postJson<{ device: RoboDevice; token: string }>(
      "/devices/pair",
      { code: pairingCode.code, deviceId },
      jwt
    );

    report("writing");
    const config =
      JSON.stringify({
        ssid,
        pass: password,
        token: paired.token,
        serverUrl: deviceServerUrl(),
      }) + "\n";
    const bytes = Buffer.from(config, "utf8");

    const statusPromise = new Promise<void>((resolve, reject) => {
      let settled = false;
      let timer: ReturnType<typeof setTimeout> | null = null;

      const settle = (error?: Error) => {
        if (settled) return;
        settled = true;
        if (timer) clearTimeout(timer);
        if (error) {
          reject(error);
        } else {
          resolve();
        }
      };

      timer = setTimeout(
        () =>
          settle(
            new ProvisionError(
              "device",
              "Robo did not confirm setup in time. Keep it nearby and try again."
            )
          ),
        STATUS_TIMEOUT_MS
      );

      monitorRef.current = connected!.monitorCharacteristicForService(
        ROBO_BLE_SERVICE,
        STATUS_CHARACTERISTIC,
        (error, characteristic: Characteristic | null) => {
          if (error) {
            settle(
              new ProvisionError(
                "device",
                error.message || "Lost the Bluetooth connection to Robo."
              )
            );
            return;
          }

          const status = Buffer.from(
            characteristic?.value ?? "",
            "base64"
          )
            .toString("utf8")
            .trim();

          if (!status) {
            return;
          }

          if (status.startsWith("error:")) {
            settle(new ProvisionError("device", statusErrorMessage(status)));
            return;
          }

          report(status as ProvisionStatus);

          if (status === "ws_ok") {
            settle();
          }
        }
      );
    });

    // If a write fails first, the status promise can reject without an awaiter.
    void statusPromise.catch(() => undefined);

    for (let offset = 0; offset < bytes.length; offset += CONFIG_CHUNK_BYTES) {
      const chunk = bytes.subarray(offset, offset + CONFIG_CHUNK_BYTES);
      await connected.writeCharacteristicWithResponseForService(
        ROBO_BLE_SERVICE,
        CONFIG_CHARACTERISTIC,
        chunk.toString("base64")
      );
    }

    await statusPromise;

    monitorRef.current?.remove();
    monitorRef.current = null;

    report("online");
    const deadline = Date.now() + ONLINE_TIMEOUT_MS;

    while (Date.now() < deadline) {
      const devices = await getDevices(jwt);
      const current = devices.find(item => item.deviceId === deviceId);

      if (current?.status === "ONLINE") {
        return { deviceId, device: current };
      }

      await sleep(2_000);
    }

    throw new ProvisionError(
      "online",
      "Robo was set up but has not come online yet. Open the device list in a moment."
    );
  } finally {
    monitorRef.current?.remove();
    manager.stopDeviceScan();

    if (connected) {
      await connected.cancelConnection().catch(() => undefined);
    }

    manager.destroy();
  }
}
