export type ChatIntent = "talk" | "task";

const CONFIRMATION_REPLY =
  /^(yes|yeah|yep|yup|sure|ok|okay|confirm|confirmed|do it|go ahead|proceed|please do|no|nope|nah|cancel|stop|reject|don'?t|never ?mind|keep it)( (please|thanks|thank you))?[.!]?$/i;

const TASK_PATTERNS: readonly RegExp[] = [
  /\b(remind me|reminder|remember to|don'?t forget)\b/i,
  /\b(create|add|delete|remove|complete|finish|mark|update|change|edit|rename|cancel|reschedule|schedule|generate|save|forget)\b/i,
  /\bset (a|an|the)? ?(timer|alarm|reminder)\b/i,
  /\b(start|begin|pause|resume|extend|end|stop) (a |the )?(timer|alarm|study session|session|pomodoro|break)\b/i,
  /\b(start studying|study session|pomodoro)\b/i,
  /\b(show|display|speak|say|tell) (me )?(my|the) (schedule|tasks?|reminders?|exams?|notes?|progress|stats|analytics|next class)\b/i,
  /\b(my|our) (tasks?|todos?|reminders?|schedule|classes|exams?|quizzes?|notes?|documents?|memories|subjects?|topics?|plans?|progress|analytics|stats|streak|deliveries|devices?|contacts?|readiness|revision)\b/i,
  /\b(next class|next exam|what('s| is) (on|next)|what do i have|what should i do|what am i doing|what (classes|exams|tasks|todos|reminders|assignments)|how many (tasks|todos|reminders|exams|classes)|when('s| is) my|due (today|tomorrow|this)|overdue|deadline|today'?s (tasks|schedule|classes)|tomorrow'?s (tasks|schedule|classes))\b/i,
  /\b(search (my|the) (documents?|notes?|materials?)|in my (documents?|notes?|materials?)|summari[sz]e (my|the|this) (document|file|pdf|notes?)|upload (a|the|my) (document|file|pdf)|re-?index)\b/i,
  /\b(take|make|write) (a|an) note\b/i,
  /(याद दिला|रिमाइंडर|टास्क|कार्य|समय सारणी|शेड्यूल|परीक्षा|एग्जाम|नोट|अलार्म|टाइमर|बनाओ|बना दो|जोड़ो|जोड़ दो|हटाओ|हटा दो|मिटाओ|मिटा दो|पूरा करो|पूर्ण करो|बदलो|बदल दो|दिखाओ|दिखा दो|चालू करो|शुरू करो|बंद करो|रोको|सहेजो|सेव करो|खोजो|खोज कर|सारांश|क्विज)/,
  /\b(yaad dila|remind karo|task banao|task bana do|bana do|jod do|jod de|hata do|mita do|pura karo|badal do|dikhao|dikha do|chalu karo|shuru karo|band karo|rok do|save karo|khojo|summary|quiz banao)\b/i,
];

/**
 * Routes a turn to either a fast conversational model (`talk`) or the
 * tool-using agent (`task`). The classifier deliberately leans toward `task`
 * for ambiguous commands so an action request is never answered without tools.
 */
export function classifyChatIntent(content: string): ChatIntent {
  const text = content.replace(/\s+/g, " ").trim();

  if (!text) {
    return "talk";
  }

  if (CONFIRMATION_REPLY.test(text)) {
    return "task";
  }

  return TASK_PATTERNS.some((pattern) => pattern.test(text)) ? "task" : "talk";
}
