import { defineConfig, devices } from '@playwright/test';

// The built page, served from a sub-path as on GitHub Pages, in three browser engines and two
// emulated phones (screen size and touch only: this is not a test on real devices).
export default defineConfig({
  testDir: 'tests',
  timeout: 90_000,
  workers: 1, // audio load of parallel pages would disturb each other
  retries: process.env.CI ? 1 : 0,
  reporter: [['list']],
  use: { baseURL: 'http://localhost:4170/anode/', locale: 'en-US', acceptDownloads: true },
  webServer: { command: 'npx vite preview --base /anode/ --port 4170 --strictPort', url: 'http://localhost:4170/anode/', reuseExistingServer: false },
  projects: [
    { name: 'chromium', use: { ...devices['Desktop Chrome'], launchOptions: { args: ['--autoplay-policy=no-user-gesture-required'] } } },
    // On a Mac without a Firefox profile folder, Playwright's Firefox may not start: set FIREFOX_HOME
    // to an empty folder that contains Library/Application Support.
    { name: 'firefox', use: { ...devices['Desktop Firefox'], ...(process.env.FIREFOX_HOME ? { launchOptions: { env: { ...process.env, HOME: process.env.FIREFOX_HOME, CFFIXED_USER_HOME: process.env.FIREFOX_HOME } as Record<string, string> } } : {}) } },
    { name: 'webkit', use: { ...devices['Desktop Safari'] } },
    { name: 'phone-chromium', use: { ...devices['Pixel 7'] }, testMatch: /page\.spec/ },
    { name: 'phone-webkit', use: { ...devices['iPhone 15'] }, testMatch: /page\.spec/ },
  ],
});
