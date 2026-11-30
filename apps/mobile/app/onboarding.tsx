import { useState } from "react";
import { zodResolver } from "@hookform/resolvers/zod";
import { Redirect, useRouter } from "expo-router";
import { Controller, useForm } from "react-hook-form";
import { Pressable, StyleSheet, Text, View } from "react-native";
import { useUpdateMeMutation } from "@/api/auth-api";
import { apiErrorMessage } from "@/api/errors";
import { Button } from "@/components/Button";
import { ErrorBanner } from "@/components/ErrorBanner";
import { Screen } from "@/components/Screen";
import { TextField } from "@/components/TextField";
import { setUser } from "@/features/auth/auth-slice";
import { type OnboardingInput, onboardingSchema } from "@/schemas";
import { useAppDispatch, useAppSelector } from "@/store";
import { colors, radii, spacing } from "@/theme";

const languages = [
  { code: "en" as const, label: "English", note: "Ready" },
  { code: "hi" as const, label: "Hindi", note: "Preview" },
];

function deviceTimezone(): string {
  try {
    return Intl.DateTimeFormat().resolvedOptions().timeZone || "UTC";
  } catch {
    return "UTC";
  }
}

export default function OnboardingScreen() {
  const router = useRouter();
  const dispatch = useAppDispatch();
  const user = useAppSelector(state => state.auth.user);
  const [updateMe, { isLoading, error }] = useUpdateMeMutation();
  const [editingTimezone, setEditingTimezone] = useState(false);
  const {
    control,
    handleSubmit,
    formState: { errors },
  } = useForm<OnboardingInput>({
    resolver: zodResolver(onboardingSchema),
    defaultValues: {
      name: user?.name ?? "",
      locale: user?.locale?.startsWith("hi") ? "hi" : "en",
      timezone: user?.timezone || deviceTimezone(),
    },
  });

  if (!user) {
    return <Redirect href="/sign-in" />;
  }

  const onSubmit = async (values: OnboardingInput) => {
    try {
      const updated = await updateMe(values).unwrap();
      dispatch(setUser(updated));
      router.replace("/(app)");
    } catch {
      // The mutation error is rendered below.
    }
  };

  return (
    <Screen>
      <View style={styles.header}>
        <Text style={styles.kicker}>SETUP</Text>
        <Text style={styles.step}>SETUP</Text>
      </View>

      <View style={styles.intro}>
        <Text style={styles.title}>Make Robo{"\n"}yours.</Text>
        <Text style={styles.subtitle}>
          Pick how Robo should speak to you. You can change this later.
        </Text>
      </View>

      {error ? (
        <ErrorBanner
          message={apiErrorMessage(
            error,
            "Could not save your preferences. Try again."
          )}
        />
      ) : null}

      <View style={styles.form}>
        <Controller
          control={control}
          name="name"
          render={({ field: { onChange, onBlur, value } }) => (
            <TextField
              autoComplete="name"
              label="Your name"
              onBlur={onBlur}
              onChangeText={onChange}
              placeholder="What should Robo call you?"
              value={value}
              error={errors.name?.message}
            />
          )}
        />

        <View style={styles.field}>
          <Text style={styles.label}>Language</Text>
          <Controller
            control={control}
            name="locale"
            render={({ field: { onChange, value } }) => (
              <View accessibilityRole="radiogroup" style={styles.languages}>
                {languages.map(language => {
                  const active = value === language.code;
                  return (
                    <Pressable
                      key={language.code}
                      accessibilityRole="radio"
                      accessibilityLabel={`${language.label}. ${language.note}`}
                      accessibilityState={{ checked: active }}
                      onPress={() => onChange(language.code)}
                      style={[
                        styles.language,
                        active ? styles.languageActive : null,
                      ]}
                    >
                      <Text
                        style={[
                          styles.languageLabel,
                          active ? styles.languageLabelActive : null,
                        ]}
                      >
                        {language.label}
                      </Text>
                      <Text
                        style={[
                          styles.languageNote,
                          active ? styles.languageNoteActive : null,
                        ]}
                      >
                        {language.note}
                      </Text>
                    </Pressable>
                  );
                })}
              </View>
            )}
          />
        </View>

        <Controller
          control={control}
          name="timezone"
          render={({ field: { onChange, onBlur, value } }) => (
            <View style={styles.timezoneBlock}>
              <Text style={styles.label}>Time zone</Text>
              {editingTimezone ? (
                <>
                  <TextField
                    autoCapitalize="none"
                    autoCorrect={false}
                    label="IANA time zone"
                    onBlur={onBlur}
                    onChangeText={onChange}
                    placeholder="Asia/Kolkata"
                    value={value}
                    error={errors.timezone?.message}
                  />
                  <Text style={styles.hint}>
                    Use an IANA name like Asia/Kolkata.
                  </Text>
                </>
              ) : (
                <View style={styles.timezoneRow}>
                  <Text style={styles.timezoneValue}>{value}</Text>
                  <Pressable
                    accessibilityRole="button"
                    accessibilityLabel="Change time zone"
                    onPress={() => setEditingTimezone(true)}
                    style={styles.timezoneAction}
                  >
                    <Text style={styles.timezoneActionLabel}>Change</Text>
                  </Pressable>
                </View>
              )}
            </View>
          )}
        />
      </View>

      <View style={styles.actions}>
        <Button
          label="Start using Robo"
          loading={isLoading}
          onPress={handleSubmit(onSubmit)}
        />
        <Pressable onPress={() => router.replace("/(app)")} style={styles.skip}>
          <Text style={styles.skipText}>Skip for now</Text>
        </Pressable>
        <Text style={styles.hint}>
          You can add your name and time zone later in Settings.
        </Text>
      </View>
    </Screen>
  );
}

const styles = StyleSheet.create({
  header: {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "space-between",
  },
  kicker: {
    color: colors.accent,
    fontSize: 11,
    fontWeight: "700",
    letterSpacing: 2,
  },
  step: {
    color: colors.textMuted,
    fontSize: 12,
    fontWeight: "600",
    letterSpacing: 1,
  },
  intro: {
    gap: spacing.md,
    paddingTop: spacing.lg,
  },
  title: {
    color: colors.text,
    fontSize: 36,
    fontWeight: "800",
    letterSpacing: -0.8,
    lineHeight: 42,
  },
  subtitle: {
    color: colors.textMuted,
    fontSize: 16,
    lineHeight: 23,
  },
  form: {
    gap: spacing.lg,
  },
  field: {
    gap: spacing.sm,
  },
  label: {
    color: colors.textMuted,
    fontSize: 13,
    fontWeight: "600",
    letterSpacing: 0.4,
    textTransform: "uppercase",
  },
  languages: {
    flexDirection: "row",
    gap: spacing.md,
  },
  language: {
    flex: 1,
    borderRadius: radii.md,
    borderWidth: 1,
    borderColor: colors.border,
    backgroundColor: colors.surfaceRaised,
    padding: spacing.lg,
    gap: spacing.xs,
  },
  languageActive: {
    borderColor: colors.accent,
    backgroundColor: colors.accentSoft,
  },
  languageLabel: {
    color: colors.text,
    fontSize: 16,
    fontWeight: "700",
  },
  languageLabelActive: {
    color: colors.accent,
  },
  languageNote: {
    color: colors.textMuted,
    fontSize: 12,
  },
  languageNoteActive: {
    color: colors.accent,
  },
  timezoneBlock: {
    gap: spacing.sm,
  },
  timezoneRow: {
    minHeight: 52,
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "space-between",
    gap: spacing.md,
    borderRadius: radii.md,
    borderWidth: 1,
    borderColor: colors.border,
    backgroundColor: colors.surfaceRaised,
    paddingHorizontal: spacing.lg,
  },
  timezoneValue: {
    color: colors.text,
    fontSize: 15,
    fontWeight: "600",
  },
  timezoneAction: {
    minHeight: 44,
    justifyContent: "center",
  },
  timezoneActionLabel: {
    color: colors.accent,
    fontSize: 14,
    fontWeight: "700",
  },
  hint: {
    color: colors.textMuted,
    fontSize: 12,
    lineHeight: 18,
  },
  actions: {
    gap: spacing.md,
    marginTop: "auto",
  },
  skip: {
    alignItems: "center",
    paddingVertical: spacing.sm,
  },
  skipText: {
    color: colors.textMuted,
    fontSize: 14,
    fontWeight: "600",
  },
});
