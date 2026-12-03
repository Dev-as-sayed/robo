import { Redirect, Tabs, router } from "expo-router";
import * as Notifications from "expo-notifications";
import { useEffect } from "react";
import { StyleSheet } from "react-native";
import { Ionicons } from "@expo/vector-icons";
import { useRegisterPushTokenMutation } from "@/api/notifications-api";
import { useRemindersQuery } from "@/api/reminders-api";
import {
  notificationRoute,
  registerForPushNotifications,
  syncLocalReminderNotifications,
} from "@/notifications";
import { activityApi, pendingActionsApi } from "@/api/registry";
import { connectAppRealtime } from "@/realtime";
import { useTranslation } from "@/i18n";
import { useAppDispatch, useAppSelector } from "@/store";
import { colors } from "@/theme";

function TabIcon({
  name,
  focused,
}: {
  name: keyof typeof Ionicons.glyphMap;
  focused: boolean;
}) {
  return (
    <Ionicons
      name={name}
      size={22}
      color={focused ? colors.accent : colors.textMuted}
    />
  );
}

export default function AppLayout() {
  const user = useAppSelector(state => state.auth.user);
  const { t } = useTranslation();
  const dispatch = useAppDispatch();
  const [registerPushToken] = useRegisterPushTokenMutation();
  const { data: reminders } = useRemindersQuery(undefined, {
    skip: !user,
  });

  useEffect(() => {
    if (!user) {
      return;
    }

    void registerForPushNotifications(input => registerPushToken(input).unwrap()).catch(
      () => false,
    );
  }, [user, registerPushToken]);

  useEffect(() => {
    if (!reminders) return;
    void syncLocalReminderNotifications(reminders).catch(() => 0);
  }, [reminders]);

  useEffect(() => {
    if (!user) return;

    return connectAppRealtime(event => {
      dispatch(pendingActionsApi.util.invalidateTags(["PendingAction"]));
      if (event.type === "action.execute") {
        dispatch(activityApi.util.invalidateTags(["Activity"]));
      }
    });
  }, [dispatch, user]);

  useEffect(() => {
    if (!user) return;

    let active = true;
    const handled = new Set<string>();
    const handle = (response: Notifications.NotificationResponse) => {
      if (!active) return;

      const notificationId = response.notification.request.identifier;
      if (handled.has(notificationId)) return;
      handled.add(notificationId);

      const route = notificationRoute(response.notification.request.content.data);
      if (route) {
        router.push(route);
      }
    };

    const subscription = Notifications.addNotificationResponseReceivedListener(handle);
    void Notifications.getLastNotificationResponseAsync()
      .then(response => {
        if (!response || !active) return;
        handle(response);
        void Notifications.clearLastNotificationResponseAsync();
      })
      .catch(() => undefined);

    return () => {
      active = false;
      subscription.remove();
    };
  }, [user]);

  if (!user) {
    return <Redirect href="/sign-in" />;
  }

  return (
    <Tabs
      screenOptions={{
        headerShown: false,
        tabBarActiveTintColor: colors.accent,
        tabBarInactiveTintColor: colors.textMuted,
        tabBarStyle: styles.tabBar,
        tabBarLabelStyle: styles.tabLabel,
        tabBarHideOnKeyboard: true,
      }}
    >
      <Tabs.Screen
        name="index"
        options={{
          title: t("nav.today"),
          tabBarIcon: ({ focused }) => (
            <TabIcon
              name={focused ? "today" : "today-outline"}
              focused={focused}
            />
          ),
        }}
      />
      <Tabs.Screen
        name="chat"
        options={{
          title: t("nav.chat"),
          tabBarIcon: ({ focused }) => (
            <TabIcon
              name={focused ? "chatbubble-ellipses" : "chatbubble-ellipses-outline"}
              focused={focused}
            />
          ),
        }}
      />
      <Tabs.Screen
        name="tasks"
        options={{
          title: t("nav.tasks"),
          tabBarIcon: ({ focused }) => (
            <TabIcon
              name={focused ? "checkbox" : "checkbox-outline"}
              focused={focused}
            />
          ),
        }}
      />
      <Tabs.Screen
        name="insights"
        options={{
          title: t("nav.insights"),
          tabBarIcon: ({ focused }) => (
            <TabIcon
              name={focused ? "stats-chart" : "stats-chart-outline"}
              focused={focused}
            />
          ),
        }}
      />
      <Tabs.Screen
        name="settings"
        options={{
          title: t("nav.settings"),
          tabBarIcon: ({ focused }) => (
            <TabIcon
              name={focused ? "settings" : "settings-outline"}
              focused={focused}
            />
          ),
        }}
      />

      <Tabs.Screen name="devices" options={{ href: null }} />
      <Tabs.Screen name="reminders" options={{ href: null }} />
      <Tabs.Screen name="schedule" options={{ href: null }} />
      <Tabs.Screen name="exams" options={{ href: null }} />
      <Tabs.Screen name="documents" options={{ href: null }} />
      <Tabs.Screen name="contacts" options={{ href: null }} />
      <Tabs.Screen name="activity" options={{ href: null }} />
      <Tabs.Screen name="study" options={{ href: null }} />
      <Tabs.Screen name="approvals" options={{ href: null }} />
      <Tabs.Screen name="memories" options={{ href: null }} />
      <Tabs.Screen name="class-notes" options={{ href: null }} />
      <Tabs.Screen name="quizzes" options={{ href: null }} />
      <Tabs.Screen name="vision" options={{ href: null }} />
      <Tabs.Screen name="setup-robo" options={{ href: null }} />
      <Tabs.Screen name="scan-robo" options={{ href: null }} />
      <Tabs.Screen name="help" options={{ href: null }} />
    </Tabs>
  );
}

const styles = StyleSheet.create({
  tabBar: {
    backgroundColor: colors.surface,
    borderTopColor: colors.border,
    borderTopWidth: 1,
    paddingTop: 6,
    paddingBottom: 6,
  },
  tabLabel: {
    fontSize: 11,
    fontWeight: "700",
  },
});
