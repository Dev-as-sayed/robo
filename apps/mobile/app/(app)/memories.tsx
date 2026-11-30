import { useState } from "react";
import { ActivityIndicator, Alert, Pressable, StyleSheet, Text, View } from "react-native";
import { useRouter } from "expo-router";
import { apiErrorMessage } from "@/api/errors";
import {
  useCreateMemoryMutation,
  useDeleteMemoryMutation,
  useMemoriesQuery,
} from "@/api/memories-api";
import { Button } from "@/components/Button";
import { Card } from "@/components/Card";
import { EmptyState } from "@/components/EmptyState";
import { ErrorBanner } from "@/components/ErrorBanner";
import { OptionList } from "@/components/OptionList";
import { Screen } from "@/components/Screen";
import { ScreenHeader } from "@/components/ScreenHeader";
import { StatusPill, type PillTone } from "@/components/StatusPill";
import { TextField } from "@/components/TextField";
import type { Memory, MemoryCategory } from "@/types";
import { colors, hitTarget, spacing } from "@/theme";

const categoryOptions: { value: MemoryCategory; label: string }[] = [
  { value: "general", label: "General" },
  { value: "preference", label: "Preference" },
  { value: "fact", label: "Fact" },
  { value: "goal", label: "Goal" },
  { value: "study", label: "Study" },
];

const categoryLabels = Object.fromEntries(
  categoryOptions.map(option => [option.value, option.label])
) as Record<MemoryCategory, string>;

const categoryTones: Record<string, PillTone> = {
  preference: "accent",
  fact: "muted",
  goal: "success",
  study: "warning",
  general: "muted",
};

function MemoryRow({ memory }: { memory: Memory }) {
  const [deleteMemory, { isLoading }] = useDeleteMemoryMutation();
  const [error, setError] = useState<string | null>(null);

  const remove = () => {
    Alert.alert("Forget memory", memory.content, [
      { text: "Cancel", style: "cancel" },
      {
        text: "Forget",
        style: "destructive",
        onPress: () => {
          setError(null);
          void deleteMemory(memory.id)
            .unwrap()
            .catch(cause =>
              setError(apiErrorMessage(cause, "Could not forget this memory."))
            );
        },
      },
    ]);
  };

  return (
    <View style={styles.row}>
      <View style={styles.rowCopy}>
        <View style={styles.rowHead}>
          <StatusPill
            label={categoryLabels[memory.category] ?? memory.category}
            tone={categoryTones[memory.category] ?? "muted"}
          />
        </View>
        <Text style={styles.rowTitle}>{memory.content}</Text>
        {error ? <ErrorBanner message={error} onRetry={() => setError(null)} retryLabel="Dismiss" /> : null}
      </View>
      <Pressable
        accessibilityRole="button"
        accessibilityLabel={`Forget memory: ${memory.content}`}
        accessibilityState={{ disabled: isLoading, busy: isLoading }}
        disabled={isLoading}
        onPress={remove}
        style={({ pressed }) => [styles.forget, pressed ? styles.pressed : null]}
      >
        <Text style={styles.forgetLabel}>{isLoading ? "Forgetting…" : "Forget"}</Text>
      </Pressable>
    </View>
  );
}

export default function MemoriesScreen() {
  const router = useRouter();
  const { data, isLoading, isError, error, refetch } = useMemoriesQuery();
  const [createMemory, { isLoading: saving }] = useCreateMemoryMutation();
  const [content, setContent] = useState("");
  const [category, setCategory] = useState<MemoryCategory>("general");
  const [formError, setFormError] = useState<string | null>(null);
  const [saved, setSaved] = useState(false);

  const save = async () => {
    setFormError(null);
    if (!content.trim()) {
      setFormError("Write something for Robo to remember.");
      return;
    }

    try {
      await createMemory({ content: content.trim(), category }).unwrap();
      setContent("");
      setCategory("general");
      setSaved(true);
      setTimeout(() => setSaved(false), 2500);
    } catch (e) {
      setFormError(apiErrorMessage(e, "Robo could not save that memory."));
    }
  };

  return (
    <Screen refreshing={isLoading} onRefresh={() => void refetch()}>
      <ScreenHeader
        kicker="MEMORY"
        onBack={router.canGoBack() ? () => router.back() : undefined}
      />
      <Text style={styles.intro}>What Robo remembers</Text>
      <Text style={styles.muted}>
        Preferences, goals and study details you asked Robo to keep.
      </Text>

      <Card title="ADD A MEMORY">
        <TextField
          label="Memory"
          value={content}
          onChangeText={setContent}
          placeholder="I prefer examples before definitions"
          multiline
          maxLength={1000}
        />
        <OptionList
          label="Category"
          options={categoryOptions}
          value={category}
          onChange={value => setCategory(value as MemoryCategory)}
        />
        {formError ? <ErrorBanner message={formError} /> : null}
        {saved ? <Text style={styles.saved}>Memory saved.</Text> : null}
        <Button
          label="Save memory"
          onPress={() => void save()}
          loading={saving}
        />
      </Card>

      {isError ? (
        <ErrorBanner
          message={apiErrorMessage(error, "Could not load your memories.")}
          onRetry={() => void refetch()}
        />
      ) : null}

      {isLoading ? (
        <View style={styles.loading}>
          <ActivityIndicator color={colors.accent} />
        </View>
      ) : !data || data.length === 0 ? (
        <EmptyState
          title="Nothing saved yet."
          body="Tell Robo to remember a preference, goal or study detail."
        />
      ) : (
        <Card title="SAVED">
          {data.map(memory => (
            <MemoryRow key={memory.id} memory={memory} />
          ))}
        </Card>
      )}
    </Screen>
  );
}

const styles = StyleSheet.create({
  intro: {
    color: colors.text,
    fontSize: 22,
    fontWeight: "700",
  },
  muted: {
    color: colors.textMuted,
    fontSize: 14,
    lineHeight: 20,
  },
  saved: {
    color: colors.accent,
    fontSize: 13,
    fontWeight: "600",
  },
  loading: {
    minHeight: 120,
    alignItems: "center",
    justifyContent: "center",
  },
  forget: {
    minHeight: hitTarget,
    justifyContent: "center",
    paddingHorizontal: spacing.sm,
  },
  forgetLabel: {
    color: colors.danger,
    fontSize: 13,
    fontWeight: "700",
  },
  pressed: {
    opacity: 0.7,
  },
  row: {
    alignItems: "flex-start",
    borderTopColor: colors.border,
    borderTopWidth: 1,
    flexDirection: "row",
    gap: spacing.sm,
    justifyContent: "space-between",
    paddingVertical: spacing.sm,
  },
  rowCopy: {
    flex: 1,
    gap: spacing.xs,
  },
  rowHead: {
    alignItems: "flex-start",
  },
  rowTitle: {
    color: colors.text,
    fontSize: 15,
    lineHeight: 21,
  },
});
