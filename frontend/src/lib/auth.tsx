import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useRef,
  useState,
  type ReactNode,
} from 'react';
import { api, setCsrfToken } from '@/lib/api';
import type { SessionPayload, User } from '@/lib/types';

interface LoginResult {
  totpRequired: boolean;
  payload?: SessionPayload;
}

interface RegisterResult {
  verificationRequired: boolean;
  payload?: SessionPayload;
}

interface AuthValue {
  user: User | null;
  loading: boolean;
  storageUsed: number;
  documentCount: number;
  login: (email: string, password: string, totp?: string) => Promise<LoginResult>;
  register: (input: {
    email: string;
    password: string;
    display_name?: string;
    invite?: string;
  }) => Promise<RegisterResult>;
  verifyTotp: (code: string) => Promise<SessionPayload>;
  logout: () => Promise<void>;
  refresh: () => Promise<void>;
  setUser: (user: User) => void;
  applySession: (payload: SessionPayload) => void;
}

const AuthContext = createContext<AuthValue | null>(null);

export function AuthProvider({ children }: { children: ReactNode }) {
  const [user, setUserState] = useState<User | null>(null);
  const [loading, setLoading] = useState(true);
  const [storageUsed, setStorageUsed] = useState(0);
  const [documentCount, setDocumentCount] = useState(0);
  const sessionEpoch = useRef(0);

  const applySession = useCallback((payload: SessionPayload) => {
    sessionEpoch.current += 1;
    setCsrfToken(payload.csrf_token ?? '');
    setUserState(payload.user);
    setStorageUsed(payload.storage_used ?? 0);
    setDocumentCount(payload.document_count ?? 0);
  }, []);

  const clear = useCallback(() => {
    sessionEpoch.current += 1;
    setCsrfToken('');
    setUserState(null);
    setStorageUsed(0);
    setDocumentCount(0);
  }, []);

  const refresh = useCallback(async () => {
    const epoch = sessionEpoch.current;
    try {
      const payload = await api<SessionPayload>('/auth/me');
      if (epoch === sessionEpoch.current) applySession(payload);
    } catch (error) {
      const status =
        error && typeof error === 'object' && 'status' in error
          ? (error as { status: number }).status
          : 0;
      if (status === 401 && epoch === sessionEpoch.current) clear();
      else if (status !== 401) throw error;
    }
  }, [applySession, clear]);

  useEffect(() => {
    let mounted = true;
    const epoch = sessionEpoch.current;
    (async () => {
      try {
        const payload = await api<SessionPayload>('/auth/me');
        if (mounted && epoch === sessionEpoch.current) applySession(payload);
      } catch {
        if (mounted && epoch === sessionEpoch.current) clear();
      } finally {
        if (mounted) setLoading(false);
      }
    })();
    return () => {
      mounted = false;
    };
  }, [applySession, clear]);

  useEffect(() => {
    const handler = () => clear();
    window.addEventListener('docforge:unauthorized', handler);
    return () => window.removeEventListener('docforge:unauthorized', handler);
  }, [clear]);

  const login = useCallback(
    async (email: string, password: string, totp?: string) => {
      const response = await api<
        | SessionPayload
        | { totp_required: true; csrf_token: string }
      >('/auth/login', {
        method: 'POST',
        json: { email, password, totp: totp || undefined },
      });
      if ('totp_required' in response) {
        setCsrfToken(response.csrf_token ?? '');
        return { totpRequired: true };
      }
      applySession(response);
      return { totpRequired: false, payload: response };
    },
    [applySession],
  );

  const verifyTotp = useCallback(
    async (code: string) => {
      const payload = await api<SessionPayload>('/auth/totp/verify', {
        method: 'POST',
        json: { code },
      });
      applySession(payload);
      return payload;
    },
    [applySession],
  );

  const register = useCallback(
    async (input: {
      email: string;
      password: string;
      display_name?: string;
      invite?: string;
    }) => {
      const response = await api<
        | SessionPayload
        | { verification_required: boolean; email: string }
      >('/auth/register', { method: 'POST', json: input });
      if ('verification_required' in response) {
        return { verificationRequired: true };
      }
      applySession(response);
      return { verificationRequired: false, payload: response };
    },
    [applySession],
  );

  const logout = useCallback(async () => {
    try {
      await api('/auth/logout', { method: 'POST' });
    } catch {
      // The cookie is cleared client-side regardless.
    }
    clear();
  }, [clear]);

  const setUser = useCallback((next: User) => setUserState(next), []);

  const value = useMemo<AuthValue>(
    () => ({
      user,
      loading,
      storageUsed,
      documentCount,
      login,
      register,
      verifyTotp,
      logout,
      refresh,
      setUser,
      applySession,
    }),
    [
      user,
      loading,
      storageUsed,
      documentCount,
      login,
      register,
      verifyTotp,
      logout,
      refresh,
      setUser,
      applySession,
    ],
  );

  return <AuthContext.Provider value={value}>{children}</AuthContext.Provider>;
}

export function useAuth() {
  const context = useContext(AuthContext);
  if (!context) throw new Error('useAuth must be used inside AuthProvider');
  return context;
}
