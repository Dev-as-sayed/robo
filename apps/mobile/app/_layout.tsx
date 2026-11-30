import "react-native-gesture-handler";
import { useEffect, useState } from "react";
import { StyleSheet, View } from "react-native";
import { Stack } from "expo-router";
import { StatusBar } from "expo-status-bar";
import * as SplashScreen from "expo-splash-screen";
import * as Sentry from "@sentry/react-native";
import { Provider } from "react-redux";
import { SafeAreaProvider } from "react-native-safe-area-context";
import { BootScreen } from "@/components/BootScreen";
import { restoreSession } from "@/features/auth/session";
import { store, useAppDispatch, useAppSelector } from "@/store";
import { colors } from "@/theme";

const sentryDsn = process.env.EXPO_PUBLIC_SENTRY_DSN;

if (sentryDsn) {
  Sentry.init({
    dsn: sentryDsn,
    environment: process.env.EXPO_PUBLIC_SENTRY_ENVIRONMENT ?? "production",
    tracesSampleRate: 0.1,
    sendDefaultPii: false,
  });
}

void SplashScreen.preventAutoHideAsync().catch(() => undefined);

const MIN_BOOT_MS = 700;

function AppShell() {
  const dispatch = useAppDispatch();
  const bootstrapped = useAppSelector(state => state.auth.bootstrapped);
  const [minElapsed, setMinElapsed] = useState(false);

  useEffect(() => {
    void dispatch(restoreSession());
  }, [dispatch]);

  useEffect(() => {
    const timer = setTimeout(() => setMinElapsed(true), MIN_BOOT_MS);

    return () => clearTimeout(timer);
  }, []);

  const ready = bootstrapped && minElapsed;

  useEffect(() => {
    if (ready) {
      void SplashScreen.hideAsync().catch(() => undefined);
    }
  }, [ready]);

  if (!ready) {
    return (
      <View style={styles.loading}>
        <StatusBar style="light" />
        <BootScreen />
      </View>
    );
  }

  return (
    <>
      <StatusBar style="light" />
      <Stack
        screenOptions={{
          headerShown: false,
          contentStyle: { backgroundColor: colors.background },
          animation: "fade",
        }}
      />
    </>
  );
}

function RootLayout() {
  return (
    <Provider store={store}>
      <SafeAreaProvider>
        <AppShell />
      </SafeAreaProvider>
    </Provider>
  );
}

export default Sentry.wrap(RootLayout);

const styles = StyleSheet.create({
  loading: {
    flex: 1,
    backgroundColor: colors.background,
  },
});
