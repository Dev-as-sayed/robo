-- AlterTable
ALTER TABLE "ScheduleEntry" ADD COLUMN     "alertAt" TIMESTAMP(3),
ADD COLUMN     "alertLeadMinutes" INTEGER,
ADD COLUMN     "alertedAt" TIMESTAMP(3);

-- CreateIndex
CREATE INDEX "ScheduleEntry_alertedAt_alertAt_idx" ON "ScheduleEntry"("alertedAt", "alertAt");
