import "dotenv/config";
import { randomBytes } from "node:crypto";
import { writeFileSync } from "node:fs";
import argon2 from "argon2";
import { PrismaClient, type UserRole } from "@prisma/client";

const prisma = new PrismaClient();

interface TestUserDefinition {
  email: string;
  name: string;
  role: UserRole;
  region: string | null;
  brand: string | null;
}

/**
 * One account per RBAC role. The USER and MODERATOR accounts share the
 * regional owner's scope so the REGIONAL_BRAND_OWNER account has somebody to
 * manage when the roles are tested.
 */
const TEST_USERS: TestUserDefinition[] = [
  {
    email: "user@robo.test",
    name: "Test User",
    role: "USER",
    region: "Dhaka",
    brand: "Robo",
  },
  {
    email: "moderator@robo.test",
    name: "Test Moderator",
    role: "MODERATOR",
    region: "Dhaka",
    brand: "Robo",
  },
  {
    email: "regional@robo.test",
    name: "Test Regional Owner",
    role: "REGIONAL_BRAND_OWNER",
    region: "Dhaka",
    brand: "Robo",
  },
  {
    email: "admin@robo.test",
    name: "Test Admin",
    role: "ADMIN",
    region: null,
    brand: null,
  },
  {
    email: "superadmin@robo.test",
    name: "Test Super Admin",
    role: "SUPER_ADMIN",
    region: null,
    brand: null,
  },
];

async function main(): Promise<void> {
  if (process.env.ALLOW_TEST_USERS !== "1") {
    throw new Error(
      "Refusing to create privileged test accounts. Set ALLOW_TEST_USERS=1 to continue."
    );
  }

  const sharedPassword = process.env.TEST_USER_PASSWORD?.trim();
  const outputPath = process.env.TEST_USER_OUTPUT?.trim();
  const rows: Array<{ email: string; role: UserRole; password: string }> = [];

  for (const definition of TEST_USERS) {
    const password = sharedPassword || randomBytes(18).toString("base64url");
    const passwordHash = await argon2.hash(password);

    await prisma.user.upsert({
      where: { email: definition.email },
      update: {
        name: definition.name,
        role: definition.role,
        status: "ACTIVE",
        region: definition.region,
        brand: definition.brand,
        passwordHash,
        suspendedAt: null,
        suspensionReason: null,
      },
      create: {
        email: definition.email,
        name: definition.name,
        role: definition.role,
        status: "ACTIVE",
        region: definition.region,
        brand: definition.brand,
        passwordHash,
      },
    });

    rows.push({
      email: definition.email,
      role: definition.role,
      password,
    });
  }

  console.log("email\trole\tpassword");
  for (const row of rows) {
    console.log(`${row.email}\t${row.role}\t${row.password}`);
  }

  if (outputPath) {
    const body = rows.map(row => `${row.email}\t${row.role}\t${row.password}`).join("\n");
    writeFileSync(outputPath, `${body}\n`, { mode: 0o600 });
    console.log(`\nCredentials written to ${outputPath} (mode 600).`);
  }

  console.log(
    "\nRe-running this script rotates every test password. Keep the output file out of git."
  );
}

main()
  .catch((error: unknown) => {
    console.error(error instanceof Error ? error.message : error);
    process.exitCode = 1;
  })
  .finally(async () => {
    await prisma.$disconnect();
  });
