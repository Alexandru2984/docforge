import { Component, Suspense, useEffect, type ReactNode } from 'react';
import { Link, Route, Routes, useLocation } from 'react-router-dom';
import { AlertTriangle } from 'lucide-react';
import {
  AdminRoute,
  AppShell,
  ProtectedRoute,
  PublicLayout,
} from '@/components/layout';
import { LandingPage } from '@/pages/LandingPage';
import { ToolsPage } from '@/pages/ToolsPage';
import { ToolLandingPage } from '@/pages/ToolLandingPage';
import { HelpPage } from '@/pages/HelpPage';
import { PrivacyPage } from '@/pages/PrivacyPage';
import { NotFoundPage } from '@/pages/NotFoundPage';
import { Button, Spinner } from '@/components/ui';
import {
  AdminPage,
  AnnotationsPage,
  BatchPage,
  BookmarksPage,
  ComparePage,
  DashboardPage,
  DraftsPage,
  EditorPage,
  ForgotPasswordPage,
  InspectPage,
  JobDetailPage,
  JobsPage,
  LibraryPage,
  LoginPage,
  OrganizePage,
  RegisterPage,
  ResetPasswordPage,
  SecurityPage,
  SettingsPage,
  ToolRunnerPage,
  TrashPage,
  VerifyEmailPage,
  ViewerPage,
  WorkflowEditorPage,
  WorkflowsPage,
  SharePage,
} from '@/pages/lazy';

class ErrorBoundary extends Component<
  { children: ReactNode },
  { error: Error | null }
> {
  state = { error: null as Error | null };

  static getDerivedStateFromError(error: Error) {
    return { error };
  }

  render() {
    if (this.state.error) {
      const isRo = document.documentElement.lang === 'ro';
      return (
        <div className="flex min-h-screen items-center justify-center bg-canvas p-6">
          <div className="max-w-md rounded-xl border border-line bg-surface p-6 text-center">
            <AlertTriangle className="mx-auto size-8 text-warn" />
            <h1 className="mt-3 font-serif text-xl font-semibold">
              {isRo ? 'Ceva nu a mers bine' : 'Something went wrong'}
            </h1>
            <p className="mt-2 text-sm text-muted">
              {isRo
                ? 'Interfața a întâmpinat o eroare neașteptată. Reîncărcarea rezolvă de obicei problema.'
                : 'The interface encountered an unexpected error. Reloading usually fixes it.'}
            </p>
            <div className="mt-4 flex justify-center gap-2">
              <Button onClick={() => window.location.reload()}>
                {isRo ? 'Reîncarcă' : 'Reload'}
              </Button>
              <Link
                to={isRo ? '/ro' : '/'}
                className="inline-flex h-10 items-center rounded-lg border border-line px-4 text-sm"
              >
                {isRo ? 'Acasă' : 'Home'}
              </Link>
            </div>
          </div>
        </div>
      );
    }
    return this.props.children;
  }
}

function ScrollToTop() {
  const location = useLocation();
  useEffect(() => {
    window.scrollTo({ top: 0, behavior: 'auto' });
  }, [location.pathname]);
  return null;
}

export function App() {
  useEffect(() => {
    document.getElementById('seo-fallback')?.remove();
  }, []);
  return (
    <ErrorBoundary>
      <ScrollToTop />
      <Suspense
        fallback={
          <div className="flex min-h-96 items-center justify-center">
            <Spinner className="size-6" />
          </div>
        }
      >
      <Routes>
        <Route element={<PublicLayout />}>
          <Route path="/" element={<LandingPage />} />
          <Route path="/ro" element={<LandingPage />} />
          <Route path="/tools" element={<ToolsPage />} />
          <Route path="/ro/tools" element={<ToolsPage />} />
          <Route path="/tools/:slug" element={<ToolLandingPage />} />
          <Route path="/ro/tools/:slug" element={<ToolLandingPage />} />
          <Route path="/help" element={<HelpPage />} />
          <Route path="/ro/help" element={<HelpPage />} />
          <Route path="/privacy" element={<PrivacyPage />} />
          <Route path="/ro/privacy" element={<PrivacyPage />} />
          <Route path="/s" element={<SharePage />} />
          <Route path="*" element={<NotFoundPage />} />
        </Route>

        <Route path="/login" element={<LoginPage />} />
        <Route path="/register" element={<RegisterPage />} />
        <Route path="/verify-email" element={<VerifyEmailPage />} />
        <Route path="/forgot-password" element={<ForgotPasswordPage />} />
        <Route path="/reset-password" element={<ResetPasswordPage />} />

        <Route element={<ProtectedRoute />}>
          <Route path="/app" element={<AppShell />}>
            <Route index element={<DashboardPage />} />
            <Route path="library" element={<LibraryPage />} />
            <Route path="drafts" element={<DraftsPage />} />
            <Route path="trash" element={<TrashPage />} />
            <Route path="documents/:id" element={<ViewerPage />} />
            <Route path="documents/:id/edit" element={<EditorPage />} />
            <Route path="organize/:id" element={<OrganizePage />} />
            <Route path="documents/:id/annotations" element={<AnnotationsPage />} />
            <Route path="documents/:id/bookmarks" element={<BookmarksPage />} />
            <Route path="documents/:id/inspect" element={<InspectPage />} />
            <Route path="workflows" element={<WorkflowsPage />} />
            <Route path="batch" element={<BatchPage />} />
            <Route path="workflows/:id" element={<WorkflowEditorPage />} />
            <Route path="tools" element={<ToolsPage />} />
            <Route path="tools/:kind" element={<ToolRunnerPage />} />
            <Route path="jobs" element={<JobsPage />} />
            <Route path="jobs/:id" element={<JobDetailPage />} />
            <Route path="compare/:left/:right" element={<ComparePage />} />
            <Route path="settings" element={<SettingsPage />} />
            <Route path="security" element={<SecurityPage />} />
            <Route element={<AdminRoute />}>
              <Route path="admin" element={<AdminPage />} />
            </Route>
          </Route>
        </Route>
      </Routes>
      </Suspense>
    </ErrorBoundary>
  );
}
