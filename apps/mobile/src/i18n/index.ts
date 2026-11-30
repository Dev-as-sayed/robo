import { getLocales } from "expo-localization";
import { I18nManager } from "react-native";
import { useAppSelector } from "@/store";

I18nManager.allowRTL(true);

export const supportedLocales = ["en", "hi"] as const;
export type SupportedLocale = (typeof supportedLocales)[number];

const en = {
  "nav.today": "Today",
  "nav.chat": "Chat",
  "nav.tasks": "Tasks",
  "nav.insights": "Insights",
  "nav.settings": "Settings",

  "app.error": "Error",
  "app.cancel": "Cancel",
  "app.confirm": "Confirm",
  "app.send": "Send",
  "app.stop": "Stop",
  "app.loading": "Loading",
  "app.refresh": "Refresh",
  "app.no_data": "No data available",
  "app.empty_state": "Nothing here yet",

  "chat.send": "Send",
  "chat.stop": "Stop",
  "chat.placeholder": "Ask Robo...",
  "chat.new_chat": "New chat",
  "chat.history": "History",

  "approvals.title": "APPROVALS",
  "approvals.nothing_waiting": "Nothing waiting for approval.",
  "approvals.prepare_call": "Prepare call",
  "approvals.prepare_message": "Prepare message",
  "approvals.call": "Call",
  "approvals.text": "Text",
  "approvals.email": "Email",
  "approvals.whatsapp": "WhatsApp",

  "exam.activate": "Activate",
  "exam.recalculate": "Recalculate",
  "exam.plan": "Study plan",
  "exam.revision_summary": "Revision summary",

  "settings.title": "Settings",
  "settings.quiet_hours": "Quiet hours",
  "settings.wake_phrase": "Wake phrase",
  "settings.nudges": "Nudges (0-20 per day)",
  "settings.cloud_ai_docs": "Cloud AI for documents",
  "settings.export": "Export",
  "settings.delete_account": "Delete account",
  "settings.sign_out": "Sign out",

  "tasks.title": "Tasks",
  "tasks.no_tasks": "No tasks",
  "tasks.create": "Create task",
  "tasks.priority.high": "High",
  "tasks.priority.medium": "Medium",
  "tasks.priority.low": "Low",

  "reminders.title": "Reminders",
  "reminders.snooze": "Snooze",
  "reminders.channels": "Channels",

  "schedule.title": "Schedule",
  "schedule.skip_today": "Skip today",
  "schedule.no_entries": "No classes scheduled",
  "schedule.delete_entry": "Delete entry",
  "schedule.no_scheduled": "Nothing scheduled.",
  "schedule.add_first_class_below": "Add your first class or event below.",
  "schedule.skip": "Skip",
  "schedule.undo_skip": "Undo skip",
  "schedule.delete": "Delete",
  "schedule.save_changes": "Save changes",
  "schedule.add_entry": "Add entry",
  "schedule.refresh": "Refresh",

  "insights.title": "Insights",
  "insights.no_data": "No data available",
  "insights.study_minutes": "Study minutes",
  "insights.completed_tasks": "Tasks completed",
  "insights.completed_quizzes": "Quizzes completed",
  "insights.upcoming_exams": "Upcoming exams",
  "insights.day_streak": "Day streak",

  "documents.title": "Documents",
  "documents.upload": "Upload",
  "documents.no_documents": "No documents",
  "documents.parsing": "Parsing…",
  "documents.ocr": "OCR…",
  "documents.chunking": "Chunking…",
  "documents.embedding": "Embedding…",
  "documents.indexed": "Indexed",
  "documents.failed": "Failed",

  "profile.name": "Name",
  "profile.locale": "Locale",
  "profile.quiet_hours": "Quiet hours",
  "profile.nudges": "Nudges per day",

  "activity.success": "Success",
  "activity.error": "Error",
  "activity.needs_confirmation": "Needs confirmation",
  "activity.filter.all": "All",
  "activity.filter.errors": "Errors",

  "tasks.filter.open": "Open",
  "tasks.filter.all": "All",
  "tasks.filter.done": "Done",
  "tasks.priority.urgent": "Urgent",

  "reminders.filter.active": "Active",
  "reminders.filter.snoozed": "Snoozed",
  "reminders.filter.completed": "Done",
  "reminders.filter.all": "All",
  "reminders.channel.device": "Device",
  "reminders.channel.phone": "Phone",
  "reminders.channel.push": "Push",
  "reminders.linked.none": "None",
  "reminders.linked.todo": "To-do",
  "reminders.linked.exam": "Exam",
  "reminders.linked.schedule": "Schedule",
  "reminders.delete": "Delete",

  "exam.give_subject": "Give the exam a subject.",
  "exam.use_date": "Use a date like 2026-12-15.",
  "exam.could_not_save": "Robo could not save that exam. Try again.",
  "exam.could_not_activate": "Robo could not activate this exam.",
  "exam.could_not_generate_plan":
    "Robo could not build a study plan for this exam.",
  "exam.could_not_approve": "Robo could not approve this plan.",
  "exam.plan_updated": "Plan updated",
  "exam.every_task_complete": "Every remaining task is already complete.",
  "exam.reschedule_summary": "{{tasks}} remaining tasks over {{days}} days.",
  "exam.could_not_recalculate": "Robo could not recalculate this plan.",
  "exam.could_not_revision_summary":
    "Robo could not build a revision summary.",
  "exam.could_not_check_readiness":
    "Robo could not check readiness for this exam.",
  "exam.delete_exam": "Delete exam",
  "exam.no_exams_yet": "No exams yet.",
  "exam.add_exam_and_plan":
    "Add an exam below and Robo can build a study plan for it.",
  "exam.activate_exam": "Activate exam",
  "exam.tasks_per_day": "Tasks per day",
  "exam.generate_plan": "Generate study plan",
  "exam.approve_plan": "Approve plan",
  "exam.recalculate_remaining": "Recalculate remaining",

  "voice.title": "Voice",
  "voice.no_pairing": "No device paired",
  "voice.pairing_code": "Pairing code",
};

type TranslationKey = keyof typeof en;

const hi: Record<TranslationKey, string> = {
  "nav.today": "आज",
  "nav.chat": "चैट",
  "nav.tasks": "काम",
  "nav.insights": "जानकारी",
  "nav.settings": "सेटिंग्स",

  "app.error": "त्रुटि",
  "app.cancel": "रद्द करें",
  "app.confirm": "पुष्टि करें",
  "app.send": "भेजें",
  "app.stop": "रोकें",
  "app.loading": "लोड हो रहा है",
  "app.refresh": "ताज़ा करें",
  "app.no_data": "कोई डेटा उपलब्ध नहीं",
  "app.empty_state": "यहां कुछ नहीं है",

  "chat.send": "भेजें",
  "chat.stop": "रोकें",
  "chat.placeholder": "रोबो से पूछें...",
  "chat.new_chat": "नई चैट",
  "chat.history": "इतिहास",

  "approvals.title": "पुष्टि करें",
  "approvals.nothing_waiting": "स्वीकृति के लिए कुछ लंबित नहीं है।",
  "approvals.prepare_call": "कॉल तैयार करें",
  "approvals.prepare_message": "संदेश तैयार करें",
  "approvals.call": "कॉल करें",
  "approvals.text": "टेक्स्ट करें",
  "approvals.email": "ईमेल",
  "approvals.whatsapp": "व्हाट्सएप",

  "exam.activate": "प्रभावी करें",
  "exam.recalculate": "रीकैलकुलेट करें",
  "exam.plan": "अध्ययन योजना",
  "exam.revision_summary": "रीजन विवरण",

  "settings.title": "सेटिंग्स",
  "settings.quiet_hours": "शांत घंटे",
  "settings.wake_phrase": "जागृत वाक्य",
  "settings.nudges": "दिन में 0-20 नडल्स",
  "settings.cloud_ai_docs": "डॉक के लिए क्लाउड AI",
  "settings.export": "निर्यात करें",
  "settings.delete_account": "खाता हटाएं",
  "settings.sign_out": "साइन आउट करें",

  "tasks.title": "कार्य",
  "tasks.no_tasks": "कोई कार्य नहीं",
  "tasks.create": "कार्य बनाएं",
  "tasks.priority.high": "उच्च",
  "tasks.priority.medium": "मध्यम",
  "tasks.priority.low": "निम्न",

  "reminders.title": "याद दिलाएं",
  "reminders.snooze": "स्नूज़ करें",
  "reminders.channels": "चैनल्स",

  "schedule.title": "समय-सारणी",
  "schedule.skip_today": "आज छोड़ें",
  "schedule.no_entries": "कोई कक्षाएं निर्धारित नहीं",
  "schedule.delete_entry": "एंट्री हटाएं",
  "schedule.no_scheduled": "कोई शेड्यूल नहीं",
  "schedule.add_first_class_below": "अपनी पहली कक्षा या कार्यक्रम नीचे जोड़ें।",
  "schedule.skip": "छोड़ें",
  "schedule.undo_skip": "स्किप रद्द करें",
  "schedule.delete": "हटाएं",
  "schedule.save_changes": "बदलाव बचाएं",
  "schedule.add_entry": "एंट्री जोड़ें",
  "schedule.refresh": "ताज़ा करें",

  "insights.title": "जानकारी",
  "insights.no_data": "कोई डेटा उपलब्ध नहीं",
  "insights.study_minutes": "अध्ययन मिनट",
  "insights.completed_tasks": "पूर्ण किए गए कार्य",
  "insights.completed_quizzes": "पूर्ण किए गए क्विज",
  "insights.upcoming_exams": "आगामी परीक्षाएं",
  "insights.day_streak": "दिन की कड़ी",

  "documents.title": "दस्तावेज",
  "documents.upload": "अपलोड करें",
  "documents.no_documents": "कोई दस्तावेज नहीं",
  "documents.parsing": "पार्सिंग…",
  "documents.ocr": "OCR…",
  "documents.chunking": "चंकिंग…",
  "documents.embedding": "एम्बेडिंग…",
  "documents.indexed": "इंडेक्स किया गया",
  "documents.failed": "विफल",

  "profile.name": "नाम",
  "profile.locale": "स्थान",
  "profile.quiet_hours": "शांत घंटे",
  "profile.nudges": "दिन में सूचनाएं",

  "activity.success": "सफल",
  "activity.error": "त्रुटि",
  "activity.needs_confirmation": "पुष्टि आवश्यक",
  "activity.filter.all": "सभी",
  "activity.filter.errors": "त्रुटियां",

  "tasks.filter.open": "खुले",
  "tasks.filter.all": "सभी",
  "tasks.filter.done": "पूर्ण",
  "tasks.priority.urgent": "अत्यावश्यक",

  "reminders.filter.active": "सक्रिय",
  "reminders.filter.snoozed": "स्नूज़ किए गए",
  "reminders.filter.completed": "पूर्ण",
  "reminders.filter.all": "सभी",
  "reminders.channel.device": "डिवाइस",
  "reminders.channel.phone": "फ़ोन",
  "reminders.channel.push": "पुश",
  "reminders.linked.none": "कोई नहीं",
  "reminders.linked.todo": "कार्य",
  "reminders.linked.exam": "परीक्षा",
  "reminders.linked.schedule": "समय-सारणी",
  "reminders.delete": "हटाएं",

  "exam.give_subject": "परीक्षा का विषय दर्ज करें।",
  "exam.use_date": "2026-12-15 जैसी तारीख दर्ज करें।",
  "exam.could_not_save": "रोबो यह परीक्षा सहेज नहीं सका। फिर से प्रयास करें।",
  "exam.could_not_activate": "रोबो इस परीक्षा को सक्रिय नहीं कर सका।",
  "exam.could_not_generate_plan":
    "रोबो इस परीक्षा के लिए अध्ययन योजना नहीं बना सका।",
  "exam.could_not_approve": "रोबो इस योजना को स्वीकृत नहीं कर सका।",
  "exam.plan_updated": "योजना अपडेट हो गई",
  "exam.every_task_complete": "सभी शेष कार्य पहले ही पूर्ण हैं।",
  "exam.reschedule_summary": "{{days}} दिनों में {{tasks}} शेष कार्य।",
  "exam.could_not_recalculate": "रोबो इस योजना की पुनर्गणना नहीं कर सका।",
  "exam.could_not_revision_summary": "रोबो रीविज़न सारांश नहीं बना सका।",
  "exam.could_not_check_readiness":
    "रोबो इस परीक्षा की तैयारी जांच नहीं कर सका।",
  "exam.delete_exam": "परीक्षा हटाएं",
  "exam.no_exams_yet": "अभी कोई परीक्षा नहीं।",
  "exam.add_exam_and_plan":
    "नीचे परीक्षा जोड़ें और रोबो उसकी अध्ययन योजना बनाएगा।",
  "exam.activate_exam": "परीक्षा सक्रिय करें",
  "exam.tasks_per_day": "प्रति दिन कार्य",
  "exam.generate_plan": "अध्ययन योजना बनाएं",
  "exam.approve_plan": "योजना स्वीकृत करें",
  "exam.recalculate_remaining": "शेष की पुनर्गणना करें",

  "voice.title": "आवाज़",
  "voice.no_pairing": "कोई डिवाइस पेयर नहीं",
  "voice.pairing_code": "पेयरिंग कोड",
};

const dictionaries: Record<SupportedLocale, Record<TranslationKey, string>> = {
  en,
  hi,
};

function deviceLocale(): string {
  return getLocales()[0]?.languageCode ?? "en";
}

export function normalizeLocale(locale: string | null | undefined): SupportedLocale {
  const primary = (locale ?? deviceLocale()).toLowerCase().split(/[-_]/)[0];
  return primary === "hi" ? "hi" : "en";
}

type TranslationValues = Record<string, string | number>;

function interpolate(template: string, values?: TranslationValues): string {
  if (!values) return template;

  return template.replace(/\{\{(\w+)\}\}/g, (match, name: string) => {
    const value = values[name];
    return value === undefined ? match : String(value);
  });
}

export function translate(
  locale: string | null | undefined,
  key: TranslationKey,
  values?: TranslationValues
): string {
  return interpolate(dictionaries[normalizeLocale(locale)][key], values);
}

export function textDirection(locale: string | null | undefined): "ltr" | "rtl" {
  return /^(ar|fa|he|ur)([-_]|$)/i.test(locale ?? "") ? "rtl" : "ltr";
}

export function useTranslation() {
  const locale = useAppSelector(state => state.auth.user?.locale);
  return {
    locale: normalizeLocale(locale),
    direction: textDirection(locale),
    t: (key: TranslationKey, values?: TranslationValues): string =>
      translate(locale, key, values),
  };
}
