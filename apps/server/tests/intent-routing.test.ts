import { describe, expect, it } from "vitest";
import { classifyChatIntent } from "../src/modules/ai/intent";

describe("chat intent routing", () => {
  it.each([
    "",
    "hey there",
    "explain photosynthesis",
    "what is the capital of France?",
    "tell me a joke",
    "how are you?",
    "can you help me understand derivatives?",
    "मुझे एक कविता सुनाओ",
  ])("routes casual text to talk: %s", (text) => {
    expect(classifyChatIntent(text)).toBe("talk");
  });

  it.each([
    "remind me to call mom at 7",
    "add a task to finish math",
    "what's on my schedule today?",
    "what is my next class?",
    "what classes do I have tomorrow?",
    "how many tasks do I have?",
    "delete the reminder",
    "summarize my document",
    "start a study session",
    "yes",
    "no thanks",
    "मुझे कल सुबह याद दिलाओ",
    "मेरे टास्क दिखाओ",
    "yaad dila do",
  ])("routes commands and personal-data queries to task: %s", (text) => {
    expect(classifyChatIntent(text)).toBe("task");
  });
});
