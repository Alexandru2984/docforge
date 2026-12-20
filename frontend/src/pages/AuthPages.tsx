import { useEffect, useRef, useState, type FormEvent, type ReactNode } from 'react';
import { Link, useNavigate, useSearchParams } from 'react-router-dom';
import {
  ArrowLeft,
  CheckCircle2,
  Eye,
  EyeOff,
  Lock,
  ShieldCheck,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { safeNext } from '@/lib/utils';
import type { Capabilities } from '@/lib/types';
import { Alert, Button, Field, Input, Spinner } from '@/components/ui';
import { Logo } from '@/components/layout';

function AuthShell({
  title,
  subtitle,
  children,
  footer,
}: {
  title: string;
  subtitle: string;
  children: ReactNode;
  footer?: ReactNode;
}) {
  return (
    <div className="grid min-h-screen bg-canvas lg:grid-cols-[1.05fr_0.95fr]">
      <div className="flex flex-col px-4 py-6 sm:px-8 lg:px-12">
        <div className="flex items-center justify-between">
          <Logo />
          <Link
            to="/"
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" /> DocForge
          </Link>
        </div>
        <div className="flex flex-1 items-center justify-center py-10">
          <div className="w-full max-w-md">
            <h1 className="font-serif text-3xl font-semibold tracking-tight">{title}</h1>
            <p className="mt-2 text-sm leading-relaxed text-muted">{subtitle}</p>
            <div className="mt-7">{children}</div>
            {footer && <div className="mt-6 text-sm text-muted">{footer}</div>}
          </div>
        </div>
        <p className="text-center text-[11px] text-muted">
          DocForge · Private document processing
        </p>
      </div>
      <div className="relative hidden overflow-hidden border-l border-line bg-[#12211f] lg:block">
        <div
          className="absolute inset-0 opacity-70"
          style={{
            backgroundImage:
              'radial-gradient(circle at 30% 20%, rgba(45,212,191,0.18), transparent 45%), radial-gradient(circle at 80% 80%, rgba(180,83,9,0.16), transparent 45%)',
          }}
        />
        <div className="relative flex h-full flex-col justify-center px-14 py-16 text-[#e7f5f1]">
          <ShieldCheck className="size-10 text-[#5eead4]" />
          <h2 className="mt-6 max-w-md font-serif text-4xl font-semibold leading-tight tracking-tight">
            Your documents stay on your server.
          </h2>
          <p className="mt-4 max-w-md text-sm leading-relaxed text-[#a7c4be]">
            No external AI processing. No advertising. No document contents in email.
            Private storage with per-user isolation.
          </p>
          <ul className="mt-8 space-y-3 text-sm text-[#d1fae5]">
            {[
              'PDF viewing, editing and page tools',
              'Romanian + English OCR',
              'Signature detection and warnings',
              'Irreversible area redaction',
            ].map((item) => (
              <li key={item} className="flex items-center gap-2.5">
                <CheckCircle2 className="size-4 text-[#5eead4]" />
                {item}
              </li>
            ))}
          </ul>
        </div>
      </div>
    </div>
  );
}

function PasswordInput({
  value,
  onChange,
  autoComplete,
  id,
  placeholder,
}: {
  value: string;
  onChange: (value: string) => void;
  autoComplete?: string;
  id?: string;
  placeholder?: string;
}) {
  const [visible, setVisible] = useState(false);
  return (
    <div className="relative">
      <Input
        id={id}
        type={visible ? 'text' : 'password'}
        value={value}
        onChange={(event) => onChange(event.target.value)}
        autoComplete={autoComplete}
        placeholder={placeholder}
        className="pr-10"
        required
      />
      <button
        type="button"
        onClick={() => setVisible((value) => !value)}
        className="absolute right-2 top-1/2 -translate-y-1/2 rounded-md p-1.5 text-muted hover:bg-surface-2 hover:text-ink"
        aria-label={visible ? 'Hide password' : 'Show password'}
      >
        {visible ? <EyeOff className="size-4" /> : <Eye className="size-4" />}
      </button>
    </div>
  );
}


export function LoginPage() {
  const { t } = useI18n();
  const { login, verifyTotp } = useAuth();
  const navigate = useNavigate();
  const [params] = useSearchParams();
  const [email, setEmail] = useState('');
  const [password, setPassword] = useState('');
  const [totpRequired, setTotpRequired] = useState(false);
  const [code, setCode] = useState('');
  const [useRecovery, setUseRecovery] = useState(false);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState('');
  usePageMeta({ title: `${t('page.login')} — DocForge`, noindex: true });

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    setLoading(true);
    setError('');
    try {
      if (totpRequired) {
        await verifyTotp(code);
        navigate(safeNext(params.get('next')), { replace: true });
        return;
      }
      const result = await login(email, password);
      if (result.totpRequired) {
        setTotpRequired(true);
      } else {
        navigate(safeNext(params.get('next')), { replace: true });
      }
    } catch (reason) {
      const code_ = reason && typeof reason === 'object' && 'code' in reason
        ? String((reason as { code: unknown }).code)
        : '';
      // The pending session is gone; restart from the password step.
      if (totpRequired && ['mfa_locked', 'session_expired', 'authentication_required'].includes(code_)) {
        setTotpRequired(false);
        setCode('');
        setPassword('');
      }
      setError(errorMessage(t, reason));
    } finally {
      setLoading(false);
    }
  };

  return (
    <AuthShell
      title={totpRequired ? t('auth.totpTitle') : t('auth.loginTitle')}
      subtitle={totpRequired ? t('auth.totpSubtitle') : t('auth.loginSubtitle')}
      footer={
        <span>
          {t('auth.noAccount')}{' '}
          <Link
            className="font-medium text-accent"
            to={params.get('next') ? `/register?next=${encodeURIComponent(safeNext(params.get('next')))}` : '/register'}
          >
            {t('auth.createAccount')}
          </Link>
        </span>
      }
    >
      <form onSubmit={(event) => void submit(event)} className="space-y-4">
        {error && <Alert tone="danger">{error}</Alert>}
        {totpRequired ? (
          <div className="space-y-2">
            <Field label={useRecovery ? t('auth.recoveryCode') : t('auth.totpCode')} required>
              {useRecovery ? (
                <Input
                  key="recovery"
                  value={code}
                  onChange={(event) =>
                    setCode(event.target.value.replace(/[^0-9a-zA-Z-]/g, '').slice(0, 11))
                  }
                  autoComplete="off"
                  autoCapitalize="none"
                  spellCheck={false}
                  autoFocus
                  className="text-center font-mono text-lg tracking-[0.2em]"
                  placeholder="xxxxx-xxxxx"
                  required
                />
              ) : (
                <Input
                  key="totp"
                  value={code}
                  onChange={(event) => setCode(event.target.value.replace(/\D/g, '').slice(0, 6))}
                  inputMode="numeric"
                  autoComplete="one-time-code"
                  autoFocus
                  className="text-center font-mono text-xl tracking-[0.35em]"
                  placeholder="000000"
                  required
                />
              )}
            </Field>
            <div className="flex items-center justify-between gap-2">
              <button
                type="button"
                className="text-xs font-medium text-accent hover:underline"
                onClick={() => {
                  setUseRecovery((value) => !value);
                  setCode('');
                }}
              >
                {useRecovery ? t('auth.useAuthenticator') : t('auth.useRecoveryCode')}
              </button>
              <button
                type="button"
                className="text-xs text-muted hover:text-ink"
                onClick={() => {
                  setTotpRequired(false);
                  setCode('');
                  setUseRecovery(false);
                  setError('');
                }}
              >
                {t('common.back')}
              </button>
            </div>
          </div>
        ) : (
          <>
            <Field label={t('auth.email')} required>
              <Input
                type="email"
                value={email}
                onChange={(event) => setEmail(event.target.value)}
                autoComplete="email"
                autoFocus
                placeholder="you@example.com"
                required
              />
            </Field>
            <Field
              label={t('auth.password')}
              id="login-password"
              required
              hint={
                <Link className="text-accent hover:underline" to="/forgot-password">
                  {t('auth.forgot')}
                </Link>
              }
            >
              <PasswordInput
                id="login-password"
                value={password}
                onChange={setPassword}
                autoComplete="current-password"
              />
            </Field>
          </>
        )}
        <Button type="submit" className="w-full" loading={loading}>
          {totpRequired
            ? t('auth.verifyCode')
            : loading
              ? t('auth.signingIn')
              : t('auth.signIn')}
        </Button>
      </form>
      <div className="mt-5 flex items-center justify-center gap-1.5 text-[11px] text-muted">
        <Lock className="size-3" />
        Session cookies are HttpOnly and SameSite=Lax.
      </div>
    </AuthShell>
  );
}

export function RegisterPage() {
  const { t } = useI18n();
  const { register } = useAuth();
  const navigate = useNavigate();
  const [params] = useSearchParams();
  const [email, setEmail] = useState('');
  const [displayName, setDisplayName] = useState('');
  const [password, setPassword] = useState('');
  const [confirm, setConfirm] = useState('');
  const [invite, setInvite] = useState(params.get('invite') ?? '');
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState('');
  const [verificationRequired, setVerificationRequired] = useState(false);
  const [capabilities, setCapabilities] = useState<Capabilities | null>(null);
  usePageMeta({ title: `${t('page.register')} — DocForge`, noindex: true });

  useEffect(() => {
    api<Capabilities>('/capabilities').then(setCapabilities).catch(() => undefined);
  }, []);

  const mode = capabilities?.registration_mode ?? 'invite';
  const closed = mode === 'closed' && !invite.trim();
  const needsInvite = mode === 'invite' && !invite.trim();

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    if (password !== confirm) {
      setError(t('error.passwordMismatch'));
      return;
    }
    if (password.length < 12) {
      setError(t('auth.passwordHint'));
      return;
    }
    setLoading(true);
    setError('');
    try {
      const result = await register({
        email,
        password,
        display_name: displayName || undefined,
        invite: invite.trim() || undefined,
      });
      if (result.verificationRequired) {
        setVerificationRequired(true);
      } else {
        navigate(safeNext(params.get('next')), { replace: true });
      }
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setLoading(false);
    }
  };

  if (verificationRequired) {
    return (
      <AuthShell
        title={t('auth.verifyTitle')}
        subtitle={t('auth.verifySubtitle')}
        footer={
          <Link className="font-medium text-accent" to="/login">
            {t('auth.signIn')}
          </Link>
        }
      >
        <Alert tone="success" title={t('auth.verifyTitle')}>
          {capabilities?.mail_configured
            ? 'Check your inbox for the verification link.'
            : 'Email delivery is not configured on this instance. Ask the administrator to verify your account.'}
        </Alert>
      </AuthShell>
    );
  }

  return (
    <AuthShell
      title={t('auth.registerTitle')}
      subtitle={t('auth.registerSubtitle')}
      footer={
        <span>
          {t('auth.haveAccount')}{' '}
          <Link className="font-medium text-accent" to="/login">
            {t('auth.signIn')}
          </Link>
        </span>
      }
    >
      <form onSubmit={(event) => void submit(event)} className="space-y-4">
        {error && <Alert tone="danger">{error}</Alert>}
        {closed && <Alert tone="warning">{t('auth.registrationClosed')}</Alert>}
        {needsInvite && (
          <Alert tone="info">{t('auth.inviteRequired')}</Alert>
        )}
        <Field label={t('auth.email')} required>
          <Input
            type="email"
            value={email}
            onChange={(event) => setEmail(event.target.value)}
            autoComplete="email"
            autoFocus
            required
          />
        </Field>
        <Field label={t('auth.displayName')} hint={t('common.optional')}>
          <Input
            value={displayName}
            onChange={(event) => setDisplayName(event.target.value)}
            autoComplete="name"
            maxLength={80}
          />
        </Field>
        <Field label={t('auth.password')} hint={t('auth.passwordHint')} id="register-password" required>
          <PasswordInput
            id="register-password"
            value={password}
            onChange={setPassword}
            autoComplete="new-password"
          />
        </Field>
        <Field label={t('auth.confirmPassword')} id="register-confirm" required>
          <PasswordInput
            id="register-confirm"
            value={confirm}
            onChange={setConfirm}
            autoComplete="new-password"
          />
        </Field>
        <Field label={t('auth.invite')} hint={t('common.optional')}>
          <Input
            value={invite}
            onChange={(event) => setInvite(event.target.value)}
            placeholder="Invitation token"
            autoComplete="off"
          />
        </Field>
        <Button
          type="submit"
          className="w-full"
          loading={loading}
          disabled={closed}
        >
          {loading ? t('auth.creating') : t('auth.createAccount')}
        </Button>
        <p className="text-[11px] leading-relaxed text-muted">{t('auth.terms')}</p>
      </form>
    </AuthShell>
  );
}

export function VerifyEmailPage() {
  const { t } = useI18n();
  const [params] = useSearchParams();
  const [state, setState] = useState<'loading' | 'success' | 'error'>('loading');
  const [message, setMessage] = useState('');
  const verifiedTokenRef = useRef<string | null>(null);
  usePageMeta({ title: `${t('page.verifyEmail')} — DocForge`, noindex: true });
  const token = params.get('token');

  useEffect(() => {
    if (!token) {
      setState('error');
      setMessage('Verification token is missing.');
      return;
    }
    if (verifiedTokenRef.current === token) return;
    verifiedTokenRef.current = token;
    api('/auth/verify-email', { method: 'POST', json: { token } })
      .then(() => setState('success'))
      .catch((reason) => {
        setState('error');
        setMessage(errorMessage(t, reason));
      });
  }, [token, t]);

  return (
    <AuthShell
      title={t('auth.verifyTitle')}
      subtitle={t('auth.verifySubtitle')}
      footer={
        <Link className="font-medium text-accent" to="/login">
          {t('auth.signIn')}
        </Link>
      }
    >
      {state === 'loading' && (
        <div className="flex items-center gap-2 text-sm text-muted">
          <Spinner /> {t('common.loading')}
        </div>
      )}
      {state === 'success' && <Alert tone="success">{t('auth.verified')}</Alert>}
      {state === 'error' && <Alert tone="danger">{message}</Alert>}
    </AuthShell>
  );
}

export function ForgotPasswordPage() {
  const { t } = useI18n();
  const [email, setEmail] = useState('');
  const [loading, setLoading] = useState(false);
  const [sent, setSent] = useState(false);
  const [error, setError] = useState('');
  usePageMeta({ title: `${t('page.forgotPassword')} — DocForge`, noindex: true });

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    setLoading(true);
    setError('');
    try {
      await api('/auth/forgot-password', { method: 'POST', json: { email } });
      setSent(true);
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setLoading(false);
    }
  };

  return (
    <AuthShell
      title={t('auth.forgotTitle')}
      subtitle={t('auth.forgotSubtitle')}
      footer={
        <Link className="font-medium text-accent" to="/login">
          {t('auth.signIn')}
        </Link>
      }
    >
      {sent ? (
        <Alert tone="success">
          If the address exists, a reset link has been queued. Without email delivery
          configured, ask an administrator for a reset link.
        </Alert>
      ) : (
        <form onSubmit={(event) => void submit(event)} className="space-y-4">
          {error && <Alert tone="danger">{error}</Alert>}
          <Field label={t('auth.email')} required>
            <Input
              type="email"
              value={email}
              onChange={(event) => setEmail(event.target.value)}
              autoComplete="email"
              required
            />
          </Field>
          <Button type="submit" className="w-full" loading={loading}>
            {t('auth.sendReset')}
          </Button>
        </form>
      )}
    </AuthShell>
  );
}

export function ResetPasswordPage() {
  const { t } = useI18n();
  const [params] = useSearchParams();
  const navigate = useNavigate();
  const [password, setPassword] = useState('');
  const [confirm, setConfirm] = useState('');
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState('');
  const [done, setDone] = useState(false);
  const redirectTimerRef = useRef<number | null>(null);
  usePageMeta({ title: `${t('page.forgotPassword')} — DocForge`, noindex: true });
  const token = params.get('token') ?? '';

  useEffect(() => {
    return () => {
      if (redirectTimerRef.current !== null) {
        window.clearTimeout(redirectTimerRef.current);
      }
    };
  }, []);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    if (password !== confirm) {
      setError(t('error.passwordMismatch'));
      return;
    }
    setLoading(true);
    setError('');
    try {
      await api('/auth/reset-password', {
        method: 'POST',
        json: { token, password },
      });
      setDone(true);
      redirectTimerRef.current = window.setTimeout(() => navigate('/login'), 1800);
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setLoading(false);
    }
  };

  return (
    <AuthShell
      title={t('auth.resetTitle')}
      subtitle={t('auth.resetSubtitle')}
      footer={
        <Link className="font-medium text-accent" to="/login">
          {t('auth.signIn')}
        </Link>
      }
    >
      {done ? (
        <Alert tone="success">Password updated. Redirecting to sign in…</Alert>
      ) : (
        <form onSubmit={(event) => void submit(event)} className="space-y-4">
          {error && <Alert tone="danger">{error}</Alert>}
          {!token && <Alert tone="danger">Reset token is missing.</Alert>}
          <Field label={t('auth.password')} hint={t('auth.passwordHint')} id="reset-password" required>
            <PasswordInput
              id="reset-password"
              value={password}
              onChange={setPassword}
              autoComplete="new-password"
            />
          </Field>
          <Field label={t('auth.confirmPassword')} id="reset-confirm" required>
            <PasswordInput
              id="reset-confirm"
              value={confirm}
              onChange={setConfirm}
              autoComplete="new-password"
            />
          </Field>
          <Button type="submit" className="w-full" loading={loading} disabled={!token}>
            {t('auth.resetButton')}
          </Button>
        </form>
      )}
    </AuthShell>
  );
}
