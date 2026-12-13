import { lazy, type ComponentType } from 'react';

function named<T extends Record<string, unknown>>(
  loader: () => Promise<T>,
  name: keyof T,
) {
  return lazy(() => loader().then((module) => ({ default: module[name] as ComponentType })));
}

export const DashboardPage = named(() => import('./DashboardPage'), 'DashboardPage');
export const LibraryPage = named(() => import('./LibraryPage'), 'LibraryPage');
export const DraftsPage = named(() => import('./DraftsPage'), 'DraftsPage');
export const TrashPage = named(() => import('./TrashPage'), 'TrashPage');
export const ViewerPage = named(() => import('./ViewerPage'), 'ViewerPage');
export const EditorPage = named(() => import('./EditorPage'), 'EditorPage');
export const OrganizePage = named(() => import('./OrganizePage'), 'OrganizePage');
export const WorkflowsPage = named(() => import('./WorkflowsPage'), 'WorkflowsPage');
export const WorkflowEditorPage = named(
  () => import('./WorkflowEditorPage'),
  'WorkflowEditorPage',
);
export const BatchPage = named(() => import('./BatchPage'), 'BatchPage');
export const ToolRunnerPage = named(() => import('./ToolRunnerPage'), 'ToolRunnerPage');
export const JobsPage = named(() => import('./JobsPages'), 'JobsPage');
export const JobDetailPage = named(() => import('./JobsPages'), 'JobDetailPage');
export const SettingsPage = named(() => import('./SettingsPages'), 'SettingsPage');
export const SecurityPage = named(() => import('./SettingsPages'), 'SecurityPage');
export const AdminPage = named(() => import('./AdminPage'), 'AdminPage');
export const ComparePage = named(() => import('./ComparePage'), 'ComparePage');
export const AnnotationsPage = named(() => import('./AnnotationsPage'), 'AnnotationsPage');
export const BookmarksPage = named(() => import('./BookmarksPage'), 'BookmarksPage');
export const InspectPage = named(() => import('./InspectPage'), 'InspectPage');
export const LoginPage = named(() => import('./AuthPages'), 'LoginPage');
export const RegisterPage = named(() => import('./AuthPages'), 'RegisterPage');
export const VerifyEmailPage = named(() => import('./AuthPages'), 'VerifyEmailPage');
export const ForgotPasswordPage = named(() => import('./AuthPages'), 'ForgotPasswordPage');
export const ResetPasswordPage = named(() => import('./AuthPages'), 'ResetPasswordPage');
export const SharePage = named(() => import('./SharePage'), 'SharePage');
