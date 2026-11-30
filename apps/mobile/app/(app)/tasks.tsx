import { useEffect, useState } from "react";
import { ActivityIndicator, Alert, Pressable, StyleSheet, Text, View } from "react-native";
import { useTranslation } from "@/i18n";
import { useLocalSearchParams, useRouter } from "expo-router";
import { Ionicons } from "@expo/vector-icons";
import { EmptyState } from "@/components/EmptyState";
import { ErrorBanner } from "@/components/ErrorBanner";
import { OptionList } from "@/components/OptionList";
import { ListScreen } from "@/components/ListScreen";
import { BottomSheet } from "@/components/BottomSheet";
import { ScreenHeader } from "@/components/ScreenHeader";
import { StatusPill, type PillTone } from "@/components/StatusPill";
import { TextField } from "@/components/TextField";
import { Button } from "@/components/Button";
import { apiErrorMessage } from "@/api/errors";
import {
  useCompleteTodoMutation,
  useCreateTodoMutation,
  useDeleteTodoMutation,
  useTodosQuery,
  useUpdateTodoMutation,
} from "@/api/todos-api";
import {
  formatDay,
  formatTime,
  isoDate,
  parseDateTime,
  startOfDay,
  toDate,
} from "@/lib/time";
import type { Todo, TodoPriority, TodoStatus } from "@/types";
import { colors, hitTarget, radii, spacing } from "@/theme";

const priorityTones: Record<TodoPriority, PillTone> = {
  urgent: "danger",
  high: "warning",
  medium: "muted",
  low: "muted",
};

function bucket(todo: Todo): "today" | "later" | "overdue" | "none" {
  if (!todo.dueAt) return "none";
  const due = startOfDay(todo.dueAt).getTime();
  const today = startOfDay(new Date()).getTime();
  if (due < today) return "overdue";
  if (due === today) return "today";

  return "later";
}

export default function TasksScreen() {
  const { t } = useTranslation();
  const router = useRouter();
  const params = useLocalSearchParams<{ new?: string }>();

  const filters: { value: TodoStatus | "all"; label: string }[] = [
    { value: "pending", label: t("tasks.filter.open") },
    { value: "all", label: t("tasks.filter.all") },
    { value: "completed", label: t("tasks.filter.done") },
  ];

  const priorities: { value: TodoPriority; label: string }[] = [
    { value: "low", label: t("tasks.priority.low") },
    { value: "medium", label: t("tasks.priority.medium") },
    { value: "high", label: t("tasks.priority.high") },
    { value: "urgent", label: t("tasks.priority.urgent") },
  ];

  const [filter, setFilter] = useState<TodoStatus | "all">("pending");
  const [title, setTitle] = useState("");
  const [dueDate, setDueDate] = useState("");
  const [dueTime, setDueTime] = useState("");
  const [subject, setSubject] = useState("");
  const [priority, setPriority] = useState<TodoPriority>("medium");
  const [formError, setFormError] = useState<string | null>(null);
  const [actionError, setActionError] = useState<string | null>(null);
  const [busyId, setBusyId] = useState<string | null>(null);
  const [sheetOpen, setSheetOpen] = useState(false);

  useEffect(() => {
    if (params.new === "1") {
      setSheetOpen(true);
      router.setParams({ new: "" });
    }
  }, [params.new, router]);

  const [createTodo, { isLoading: creating }] = useCreateTodoMutation();
  const [updateTodo] = useUpdateTodoMutation();
  const [completeTodo] = useCompleteTodoMutation();
  const [deleteTodo] = useDeleteTodoMutation();

  const { data, isLoading, isFetching, isError, error, refetch } = useTodosQuery();

  const todos = (data ?? []).filter(todo =>
    filter === "all" ? true : todo.status === filter
  );

  const reset = () => {
    setTitle("");
    setDueDate("");
    setDueTime("");
    setSubject("");
    setPriority("medium");
    setFormError(null);
  };

  const submit = async () => {
    if (!title.trim()) {
      setFormError("Give the task a title.");
      return;
    }

    let due: string | undefined;

    if (dueDate.trim()) {
      const parsed = parseDateTime(dueDate, dueTime.trim() || undefined);
      if (!parsed) {
        setFormError("Use a date like 2026-10-30 and a time like 18:00.");
        return;
      }
      due = parsed;
    }

    try {
      await createTodo({
        title: title.trim(),
        priority,
        ...(due ? { due } : {}),
        ...(subject.trim() ? { subject: subject.trim() } : {}),
      }).unwrap();
      reset();
      setSheetOpen(false);
    } catch {
      setFormError("Robo could not save that task. Try again.");
    }
  };

  const remove = (todo: Todo) => {
    Alert.alert("Delete task", todo.title, [
      { text: "Cancel", style: "cancel" },
      {
        text: "Delete",
        style: "destructive",
        onPress: () => {
          setActionError(null);
          setBusyId(todo.id);
          void deleteTodo(todo.id)
            .unwrap()
            .catch(caught =>
              setActionError(apiErrorMessage(caught, "Could not delete that task."))
            )
            .finally(() => setBusyId(null));
        },
      },
    ]);
  };

  const toggle = async (todo: Todo, done: boolean) => {
    setActionError(null);
    setBusyId(todo.id);
    try {
      if (done) {
        await updateTodo({ id: todo.id, status: "pending" }).unwrap();
      } else {
        await completeTodo(todo.id).unwrap();
      }
    } catch (caught) {
      setActionError(
        apiErrorMessage(caught, "Could not update that task.")
      );
    } finally {
      setBusyId(null);
    }
  };

  const priorityLabel = (value: TodoPriority): string =>
    t(
      value === "urgent"
        ? "tasks.priority.urgent"
        : value === "high"
          ? "tasks.priority.high"
          : value === "medium"
            ? "tasks.priority.medium"
            : "tasks.priority.low"
    );

  return (
    <>
      <ListScreen
        data={todos}
        keyExtractor={todo => todo.id}
        extraData={busyId}
        refreshing={isFetching}
        onRefresh={() => void refetch()}
        ListHeaderComponent={
          <>
            <ScreenHeader
              kicker="TASKS"
              right={
                <Pressable
                  accessibilityRole="button"
                  accessibilityLabel="Add a task"
                  onPress={() => setSheetOpen(true)}
                  style={styles.addButton}
                >
                  <Ionicons name="add" size={24} color={colors.accent} />
                </Pressable>
              }
            />

            <OptionList
              label="Show"
              value={filter}
              options={filters}
              onChange={setFilter}
            />

            {isError ? (
              <ErrorBanner
                message={
                  typeof error === "string" ? error : "Tasks could not be loaded."
                }
                onRetry={() => void refetch()}
              />
            ) : null}
            {actionError ? (
              <ErrorBanner
                message={actionError}
                onRetry={() => setActionError(null)}
                retryLabel="Dismiss"
              />
            ) : null}
          </>
        }
        ListEmptyComponent={
          isLoading ? (
            <View style={styles.loading}>
              <ActivityIndicator color={colors.accent} />
            </View>
          ) : (
            <EmptyState
              title="Nothing here."
              body="Add your first task with the + button, or ask Robo in chat."
            />
          )
        }
        renderItem={({ item: todo }) => {
          const done = todo.status === "completed";
          const group = bucket(todo);

          return (
            <View style={styles.row}>
              <Pressable
                accessibilityRole="checkbox"
                accessibilityState={{
                  checked: done,
                  busy: busyId === todo.id,
                  disabled: busyId !== null,
                }}
                accessibilityLabel={
                  done ? `Reopen ${todo.title}` : `Complete ${todo.title}`
                }
                onPress={() => void toggle(todo, done)}
                disabled={busyId !== null}
                hitSlop={8}
                style={[styles.checkbox, done ? styles.checkboxOn : null]}
              >
                {busyId === todo.id ? (
                  <ActivityIndicator size="small" color={colors.accent} />
                ) : (
                  <Text style={styles.checkboxMark}>{done ? "✓" : "○"}</Text>
                )}
              </Pressable>

              <View style={styles.rowCopy}>
                <Text
                  style={[styles.rowTitle, done ? styles.rowTitleDone : null]}
                  numberOfLines={2}
                >
                  {todo.title}
                </Text>
                <Text style={styles.rowMeta}>
                  {todo.dueAt
                    ? `${group === "overdue" ? "Overdue" : formatDay(todo.dueAt)}${
                        todo.dueAt.includes("T") &&
                        toDate(todo.dueAt).getHours() !== 0
                          ? ` · ${formatTime(todo.dueAt)}`
                          : ""
                      }`
                    : "No due date"}
                  {todo.subject ? ` · ${todo.subject}` : ""}
                </Text>
              </View>

              <StatusPill
                label={priorityLabel(todo.priority)}
                tone={priorityTones[todo.priority]}
              />

              <Pressable
                accessibilityRole="button"
                accessibilityLabel={`Delete ${todo.title}`}
                accessibilityState={{ disabled: busyId !== null }}
                onPress={() => remove(todo)}
                disabled={busyId !== null}
                style={styles.removeButton}
              >
                <Text style={styles.remove}>✕</Text>
              </Pressable>
            </View>
          );
        }}
      />

      <BottomSheet
        visible={sheetOpen}
        onClose={() => setSheetOpen(false)}
        title="New task"
      >
        <TextField
          label="Title"
          value={title}
          onChangeText={setTitle}
          placeholder="Finish physics worksheet"
        />
        <TextField
          label="Due date"
          value={dueDate}
          onChangeText={setDueDate}
          placeholder={isoDate(new Date())}
          autoCapitalize="none"
          keyboardType="numbers-and-punctuation"
        />
        <TextField
          label="Time"
          value={dueTime}
          onChangeText={setDueTime}
          placeholder="18:00"
          autoCapitalize="none"
          keyboardType="numbers-and-punctuation"
        />
        <TextField
          label="Subject"
          value={subject}
          onChangeText={setSubject}
          placeholder="Physics"
          autoCapitalize="words"
        />
        <OptionList
          label="Priority"
          value={priority}
          options={priorities}
          onChange={setPriority}
        />
        {formError ? <ErrorBanner message={formError} /> : null}
        <Button
          label="Add task"
          onPress={() => void submit()}
          loading={creating}
        />
      </BottomSheet>
    </>
  );
}

const styles = StyleSheet.create({
  muted: {
    color: colors.textMuted,
    fontSize: 14,
  },
  loading: {
    minHeight: 120,
    alignItems: "center",
    justifyContent: "center",
  },
  addButton: {
    width: 44,
    height: 44,
    alignItems: "center",
    justifyContent: "center",
  },
  removeButton: {
    width: hitTarget,
    height: hitTarget,
    alignItems: "center",
    justifyContent: "center",
  },
  row: {
    flexDirection: "row",
    alignItems: "center",
    gap: spacing.md,
    borderRadius: radii.md,
    borderWidth: 1,
    borderColor: colors.border,
    backgroundColor: colors.surface,
    padding: spacing.lg,
  },
  checkbox: {
    width: 28,
    height: 28,
    borderRadius: 14,
    borderWidth: 1,
    borderColor: colors.border,
    alignItems: "center",
    justifyContent: "center",
  },
  checkboxOn: {
    borderColor: colors.accent,
    backgroundColor: colors.accentSoft,
  },
  checkboxMark: {
    color: colors.accent,
    fontSize: 15,
  },
  rowCopy: {
    flex: 1,
    gap: 2,
  },
  rowTitle: {
    color: colors.text,
    fontSize: 15,
    fontWeight: "700",
  },
  rowTitleDone: {
    color: colors.textMuted,
    textDecorationLine: "line-through",
  },
  rowMeta: {
    color: colors.textMuted,
    fontSize: 12,
  },
  remove: {
    color: colors.textMuted,
    fontSize: 16,
    paddingHorizontal: spacing.xs,
  },
  refresh: {
    alignItems: "center",
    paddingVertical: spacing.md,
  },
  refreshLabel: {
    color: colors.textMuted,
    fontSize: 14,
    fontWeight: "700",
  },
  pressed: {
    opacity: 0.82,
  },
});
