import { useCallback, useEffect, useState } from "react";
import { ActivityIndicator, Alert, Pressable, StyleSheet, Text, View } from "react-native";
import {
  getDocumentAsync,
  type DocumentPickerResult,
} from "expo-document-picker";
import { useFocusEffect, useRouter } from "expo-router";
import { apiErrorMessage } from "@/api/errors";
import { useUpdateConsentMutation } from "@/api/account-api";
import {
  useDeleteDocumentMutation,
  useDocumentsQuery,
  useReindexDocumentMutation,
  useUploadDocumentMutation,
} from "@/api/documents-api";
import { Button } from "@/components/Button";
import { Card } from "@/components/Card";
import { EmptyState } from "@/components/EmptyState";
import { ErrorBanner } from "@/components/ErrorBanner";
import { ListScreen } from "@/components/ListScreen";
import { ScreenHeader } from "@/components/ScreenHeader";
import { StatusPill, type PillTone } from "@/components/StatusPill";
import { TextField } from "@/components/TextField";
import { relativeTime } from "@/lib/time";
import type { DocumentStatus, StudyDocument } from "@/types";
import { colors, hitTarget, radii, spacing } from "@/theme";

const statusTones: Record<DocumentStatus, PillTone> = {
  pending: "muted",
  uploaded: "muted",
  parsing: "warning",
  ocr: "warning",
  chunking: "warning",
  embedding: "warning",
  indexed: "success",
  failed: "danger",
};

const statusLabels: Record<DocumentStatus, string> = {
  pending: "Waiting",
  uploaded: "Uploaded",
  parsing: "Parsing",
  ocr: "Reading",
  chunking: "Chunking",
  embedding: "Indexing",
  indexed: "Ready",
  failed: "Failed",
};

const mimeLabels: Record<string, string> = {
  "application/pdf": "PDF",
  "text/plain": "Text",
  "text/markdown": "Markdown",
  "application/vnd.openxmlformats-officedocument.wordprocessingml.document": "Word",
  "application/vnd.openxmlformats-officedocument.presentationml.presentation": "PowerPoint",
  "image/png": "Image",
  "image/jpeg": "Image",
};

const pickerTypes = [
  "application/pdf",
  "text/plain",
  "text/markdown",
  "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
  "application/vnd.openxmlformats-officedocument.presentationml.presentation",
  "image/png",
  "image/jpeg",
];

function formatSize(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`;

  const kb = bytes / 1024;
  if (kb < 1024) return `${kb.toFixed(1)} KB`;

  return `${(kb / 1024).toFixed(1)} MB`;
}

async function pickFile(): Promise<DocumentPickerResult | null> {
  try {
    return await getDocumentAsync({
      type: pickerTypes,
      copyToCacheDirectory: true,
    });
  } catch {
    return null;
  }
}

export default function DocumentsScreen() {
  const router = useRouter();

  const [subject, setSubject] = useState("");
  const [uploadError, setUploadError] = useState<string | null>(null);
  const [uploadNote, setUploadNote] = useState<string | null>(null);
  const [actionError, setActionError] = useState<string | null>(null);
  const [busyId, setBusyId] = useState<string | null>(null);

  const { data, isLoading, isFetching, isError, error, refetch } =
    useDocumentsQuery();
  const [uploadDocument, { isLoading: uploading }] =
    useUploadDocumentMutation();
  const [deleteDocument] = useDeleteDocumentMutation();
  const [reindexDocument] = useReindexDocumentMutation();
  const [updateConsent] = useUpdateConsentMutation();

  const documents = data ?? [];
  const processing = documents.some(
    doc => doc.status !== "indexed" && doc.status !== "failed"
  );

  useEffect(() => {
    if (!processing) {
      return;
    }

    const timer = setInterval(() => {
      void refetch();
    }, 4000);

    return () => clearInterval(timer);
  }, [processing, refetch]);

  useFocusEffect(
    useCallback(() => {
      void refetch();
    }, [refetch])
  );

  const chooseFile = async () => {
    setUploadError(null);

    const picked = await pickFile();

    if (!picked) {
      setUploadError("The file picker could not open on this device.");
      return;
    }

    if (picked.canceled) return;

    const asset = picked.assets[0];
    if (!asset) {
      setUploadError("The picker returned no file. Try again.");
      return;
    }

    const trimmedSubject = subject.trim();

    try {
      await uploadDocument({
        uri: asset.uri,
        name: asset.name,
        type: asset.mimeType ?? "application/octet-stream",
        ...(trimmedSubject ? { subject: trimmedSubject } : {}),
      }).unwrap();
      setSubject("");
      setUploadNote(`${asset.name} uploaded. Indexing now.`);
      void updateConsent({
        kind: "DOCUMENTS",
        granted: true,
        source: "document-upload",
      });
    } catch (cause) {
      setUploadError(
        apiErrorMessage(cause, `Robo could not upload ${asset.name}.`)
      );
    }
  };

  const remove = (doc: StudyDocument) => {
    Alert.alert("Delete document", doc.originalName, [
      { text: "Cancel", style: "cancel" },
      {
        text: "Delete",
        style: "destructive",
        onPress: () => {
          setActionError(null);
          setBusyId(doc.id);
          void deleteDocument(doc.id)
            .unwrap()
            .catch(cause => {
              setActionError(
                apiErrorMessage(cause, `Robo could not delete ${doc.originalName}.`)
              );
            })
            .finally(() => setBusyId(null));
        },
      },
    ]);
  };

  const reindex = async (doc: StudyDocument) => {
    setActionError(null);
    setBusyId(doc.id);

    try {
      await reindexDocument(doc.id).unwrap();
    } catch (cause) {
      setActionError(
        apiErrorMessage(cause, `Robo could not re-index ${doc.originalName}.`)
      );
    } finally {
      setBusyId(null);
    }
  };

  const renderDocument = ({ item: doc }: { item: StudyDocument }) => (
    <View style={styles.row}>
      <View style={styles.rowCopy}>
        <Text style={styles.rowTitle} numberOfLines={2}>
          {doc.originalName}
        </Text>
        <Text style={styles.rowMeta}>
          {formatSize(doc.size)}
          {doc.mimeType ? ` · ${mimeLabels[doc.mimeType] ?? "File"}` : ""}
          {doc.subject ? ` · ${doc.subject}` : ""}
          {doc.chunkCount > 0 ? ` · ${doc.chunkCount} chunks` : ""}
          {` · ${relativeTime(doc.createdAt)}`}
        </Text>
      </View>

      <StatusPill
        label={statusLabels[doc.status]}
        tone={statusTones[doc.status]}
      />

      <View style={styles.actions}>
        {doc.status === "failed" || doc.status === "indexed" ? (
          <Pressable
            accessibilityRole="button"
            accessibilityLabel={`Re-index ${doc.originalName}`}
            disabled={busyId !== null}
            onPress={() => void reindex(doc)}
            style={[
              styles.actionButton,
              busyId !== null ? styles.actionDisabled : null,
            ]}
          >
            <Text style={styles.reindex}>
              {busyId === doc.id
                ? "Working…"
                : doc.status === "failed"
                  ? "Retry"
                  : "Re-index"}
            </Text>
          </Pressable>
        ) : null}

        <Pressable
          accessibilityRole="button"
          accessibilityLabel={`Delete ${doc.originalName}`}
          disabled={busyId !== null}
          onPress={() => remove(doc)}
          style={[
            styles.actionButton,
            busyId !== null ? styles.actionDisabled : null,
          ]}
        >
          <Text style={styles.remove}>✕</Text>
        </Pressable>
      </View>
    </View>
  );

  return (
    <ListScreen
      data={documents}
      keyExtractor={doc => doc.id}
      renderItem={renderDocument}
      extraData={busyId}
      refreshing={isFetching}
      onRefresh={() => void refetch()}
      ListHeaderComponent={
        <>
          <ScreenHeader kicker="DOCUMENTS" onBack={() => router.back()} />

          <Card title="EXPLAIN A PHOTO">
            <Text style={styles.muted}>
              Snapped a formula or diagram? Robo can read the photo and explain it.
            </Text>
            <Button
              label="Explain a photo"
              onPress={() => router.push("/vision")}
            />
          </Card>

          {isError ? (
            <ErrorBanner
              message={apiErrorMessage(
                error,
                "Your documents could not be loaded."
              )}
              onRetry={() => void refetch()}
            />
          ) : null}

          {uploadError ? <ErrorBanner message={uploadError} /> : null}
          {uploadNote ? (
            <Text accessibilityLiveRegion="polite" style={styles.uploadNote}>
              {uploadNote}
            </Text>
          ) : null}
          {actionError ? <ErrorBanner message={actionError} /> : null}

          {processing ? (
            <Text style={styles.muted}>
              {isFetching
                ? "Checking progress…"
                : "Robo is indexing your documents."}
            </Text>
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
            title="No documents yet."
            body="Pick a PDF or text file below to add it to Robo's library."
          />
        )
      }
      ListFooterComponent={
        <>
          <Text style={styles.caption}>
            Robo stores the file securely and indexes its text for search. Retry
            a failed document or re-index one after changing embedding models.
          </Text>

          <Card title="ADD A DOCUMENT">
            <TextField
              label="Subject (optional)"
              value={subject}
              onChangeText={setSubject}
              placeholder="Biology notes"
              autoCapitalize="words"
            />
            <Text style={styles.caption}>
              PDF, Word, PowerPoint, text, Markdown, PNG or JPEG. Up to 25 MB.
            </Text>
            <Button
              label="Choose file"
              onPress={() => void chooseFile()}
              loading={uploading}
            />
          </Card>

          <Pressable
            accessibilityRole="button"
            onPress={() => void refetch()}
            style={({ pressed }) => [
              styles.refresh,
              pressed ? styles.pressed : null,
            ]}
          >
            <Text style={styles.refreshLabel}>Refresh</Text>
          </Pressable>
        </>
      }
    />
  );
}

const styles = StyleSheet.create({
  muted: {
    color: colors.textMuted,
    fontSize: 14,
  },
  list: {
    gap: spacing.md,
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
  rowCopy: {
    flex: 1,
    gap: 2,
  },
  rowTitle: {
    color: colors.text,
    fontSize: 15,
    fontWeight: "700",
  },
  rowMeta: {
    color: colors.textMuted,
    fontSize: 12,
  },
  caption: {
    color: colors.textMuted,
    fontSize: 12,
    lineHeight: 18,
    paddingTop: spacing.xs,
  },
  actions: {
    alignItems: "flex-end",
    gap: spacing.sm,
  },
  actionButton: {
    minHeight: hitTarget,
    justifyContent: "center",
  },
  actionDisabled: {
    opacity: 0.45,
  },
  loading: {
    minHeight: 120,
    alignItems: "center",
    justifyContent: "center",
  },
  uploadNote: {
    color: colors.accent,
    fontSize: 13,
    fontWeight: "600",
  },
  reindex: {
    color: colors.accent,
    fontSize: 12,
    fontWeight: "600",
  },
  remove: {
    color: colors.textMuted,
    fontSize: 16,
    paddingHorizontal: spacing.xs,
  },
  refresh: {
    alignItems: "center",
    justifyContent: "center",
    minHeight: hitTarget,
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
