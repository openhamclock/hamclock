/**
 * App lifecycle state machine and first-run logic (pure, no React or native calls), fed by
 * HcEngine.getStatus(). Kept apart from App.tsx so it can be unit-tested (test/lifecycle.test.ts).
 */
import type {EngineStatus} from './engine';

export type Lifecycle =
  | 'STARTING' // engine starting, or running but the live port isn't listening yet
  | 'READY' // live port listening: show the WebView
  | 'RESTARTING'
  | 'STOPPED' // engine stopped or exited on its own
  | 'ERROR';

export type PanelPage = 'main' | 'settings' | 'licenses';

export interface AppState {
  lifecycle: Lifecycle;
  status: EngineStatus | null;
  /** Bumped to force the WebView to reload (new key). */
  webGeneration: number;
  webError: string | null;
  webLoaded: boolean;
  settingsOpen: boolean;
  panelPage: PanelPage;
  /** The user chose "Set up on this TV instead" on the first-run screen (this launch only). */
  setupOnTv: boolean;
  /**
   * Set by a LAN access change (RESTART_REQUESTED with hold), cleared by RESTART_HOLD_DONE after a
   * minimum time (App). The restart itself takes about a second, too short to see the notice.
   */
  restartHold: boolean;
}

export type AppEvent =
  | {type: 'ENGINE_STATUS'; status: EngineStatus}
  | {type: 'ENGINE_ERROR'; message: string}
  | {type: 'RESTART_REQUESTED'; keepPanel?: boolean; hold?: boolean}
  | {type: 'RESTART_HOLD_DONE'}
  | {type: 'WEB_LOADED'}
  | {type: 'WEB_ERROR'; message: string}
  | {type: 'WEB_RELOAD'}
  | {type: 'OPEN_SETTINGS'}
  | {type: 'CLOSE_SETTINGS'}
  | {type: 'PANEL_PAGE'; page: PanelPage}
  | {type: 'SETUP_ON_TV'};

export const initialState: AppState = {
  lifecycle: 'STARTING',
  status: null,
  webGeneration: 0,
  webError: null,
  webLoaded: false,
  settingsOpen: false,
  panelPage: 'main',
  setupOnTv: false,
  restartHold: false,
};

/** First-run screen: Setup needed, the user hasn't chosen the TV, and the engine is up or coming up. */
export function firstRunVisible(s: AppState): boolean {
  return (
    s.status?.setupComplete === false && !s.setupOnTv && s.lifecycle !== 'STOPPED' && s.lifecycle !== 'ERROR'
  );
}

export function lifecycleFromStatus(prev: Lifecycle, s: EngineStatus): Lifecycle {
  const liveUp = s.listening.includes(s.liveRwPort);
  switch (s.state) {
    case 'running':
      return liveUp ? 'READY' : prev === 'RESTARTING' ? 'RESTARTING' : 'STARTING';
    case 'starting':
    case 'idle':
      return prev === 'RESTARTING' ? 'RESTARTING' : 'STARTING';
    case 'stopping':
      return prev === 'READY' || prev === 'RESTARTING' ? 'RESTARTING' : prev;
    case 'stopped':
    case 'exited':
      return 'STOPPED';
    case 'error':
      return 'ERROR';
  }
}

export function lifecycleReducer(s: AppState, e: AppEvent): AppState {
  switch (e.type) {
    case 'ENGINE_STATUS': {
      const lifecycle = lifecycleFromStatus(s.lifecycle, e.status);
      // A new engine run means a fresh live server: reload the page.
      const newRun = s.status !== null && e.status.runCount !== s.status.runCount;
      const reload = newRun || (lifecycle === 'READY' && s.lifecycle !== 'READY');
      return {
        ...s,
        lifecycle,
        status: e.status,
        ...(reload ? {webGeneration: s.webGeneration + 1, webError: null, webLoaded: false} : {}),
      };
    }
    case 'ENGINE_ERROR':
      return {...s, lifecycle: 'ERROR', webError: e.message};
    case 'RESTART_REQUESTED':
      return {
        ...s,
        lifecycle: 'RESTARTING',
        settingsOpen: e.keepPanel ? s.settingsOpen : false,
        webLoaded: false,
        restartHold: !!e.hold,
      };
    case 'RESTART_HOLD_DONE':
      return {...s, restartHold: false};
    case 'WEB_LOADED':
      return {...s, webLoaded: true, webError: null};
    case 'WEB_ERROR':
      return {...s, webLoaded: false, webError: e.message};
    case 'WEB_RELOAD':
      return {...s, webGeneration: s.webGeneration + 1, webError: null, webLoaded: false};
    case 'OPEN_SETTINGS':
      return {...s, settingsOpen: true, panelPage: 'main'};
    case 'CLOSE_SETTINGS':
      return {...s, settingsOpen: false};
    case 'PANEL_PAGE':
      return {...s, panelPage: e.page};
    case 'SETUP_ON_TV':
      return {...s, setupOnTv: true};
  }
}

/**
 * The engine is (re)starting and not serving yet, or a LAN restart's minimum display time hasn't
 * passed. The settings panel shows this in place of the address and QR code (the status card is
 * behind the panel), and ignores the LAN button meanwhile.
 */
export function engineBusy(s: AppState): boolean {
  return s.lifecycle === 'RESTARTING' || s.lifecycle === 'STARTING' || s.restartHold;
}

/**
 * Which page the address and QR code point at, as in the Android app's settings tabs: the live
 * clock (live.html on the live R/W port) or one of the REST web pages (antennas.html, adif.html,
 * parks.html on the REST port).
 */
export type LanTarget = 'live' | 'antennas' | 'adif' | 'parks';

const TARGET_PATHS: Record<LanTarget, {rest: boolean; path: string}> = {
  live: {rest: false, path: 'live.html'},
  antennas: {rest: true, path: 'antennas.html'},
  adif: {rest: true, path: 'adif.html'},
  parks: {rest: true, path: 'parks.html'},
};

function targetPortPath(s: EngineStatus, target: LanTarget): string {
  const {rest, path} = TARGET_PATHS[target];
  return `${rest ? s.restPort : s.liveRwPort}/${path}`;
}

/** URLs another device can open: mDNS name first once announced, then the IP addresses. */
export function lanUrls(s: EngineStatus, target: LanTarget = 'live'): {mdnsUrl: string | null; ipUrls: string[]} {
  const pp = targetPortPath(s, target);
  const mdnsUrl = s.mdnsState === 'announced' && s.mdnsHost ? `http://${s.mdnsHost}:${pp}` : null;
  const ipUrls = (s.lanAddresses ?? []).map(a => `http://${a}:${pp}`);
  return {mdnsUrl, ipUrls};
}

/**
 * The REST pages (antennas.html, adif.html, parks.html) are served by the REST server, which
 * HamClock starts only after Setup; until then their addresses wouldn't answer.
 * restPort -1: REST is off (its ports were taken).
 */
export function restReady(s: EngineStatus | null): boolean {
  return !!s && s.restPort > 0 && (s.listening ?? []).includes(s.restPort);
}

/** Alias kept for existing callers. */
export const antennasReady = restReady;

/** The URL QR codes encode: always the first IP URL (decision 4), never .local. */
export function qrUrlFor(s: EngineStatus | null, target: LanTarget = 'live'): string | null {
  if (!s?.lanAccess) return null;
  if (TARGET_PATHS[target].rest && !restReady(s)) return null;
  return lanUrls(s, target).ipUrls[0] ?? null;
}
