import { useEffect, useRef } from 'react';
import { useNavigate } from 'react-router-dom';
import { useI18n } from '@/lib/i18n';
import { Button, Dialog } from '@/components/ui';

const GO_TARGETS: Record<string, string> = {
  d: '/app',
  l: '/app/library',
  t: '/app/tools',
  j: '/app/jobs',
  w: '/app/workflows',
  s: '/app/settings',
};

function typingTarget(target: EventTarget | null): boolean {
  if (!(target instanceof HTMLElement)) return false;
  return (
    target.isContentEditable ||
    ['INPUT', 'TEXTAREA', 'SELECT'].includes(target.tagName) ||
    Boolean(target.closest('dialog[open]'))
  );
}

/**
 * Single-key shortcuts for the workspace. They are ignored while typing or
 * when a dialog is open, and never use modifier keys (Ctrl+K is separate).
 */
export function useWorkspaceShortcuts({
  onHelp,
  onSearch,
}: {
  onHelp: () => void;
  onSearch: () => void;
}): void {
  const navigate = useNavigate();
  const pendingGo = useRef(0);

  useEffect(() => {
    const listener = (event: KeyboardEvent) => {
      if (event.ctrlKey || event.metaKey || event.altKey || event.defaultPrevented) return;
      if (typingTarget(event.target)) return;
      const key = event.key.toLowerCase();
      if (pendingGo.current && Date.now() - pendingGo.current < 1500) {
        pendingGo.current = 0;
        const target = GO_TARGETS[key];
        if (target) {
          event.preventDefault();
          navigate(target);
        }
        return;
      }
      if (event.key === '?') {
        event.preventDefault();
        onHelp();
      } else if (event.key === '/') {
        event.preventDefault();
        onSearch();
      } else if (key === 'u') {
        event.preventDefault();
        navigate('/app/library?upload=1');
      } else if (key === 'g') {
        pendingGo.current = Date.now();
      }
    };
    window.addEventListener('keydown', listener);
    return () => window.removeEventListener('keydown', listener);
  }, [navigate, onHelp, onSearch]);
}

export function ShortcutsDialog({ open, onClose }: { open: boolean; onClose: () => void }) {
  const { t } = useI18n();
  const rows: Array<[string[], string]> = [
    [['Ctrl', 'K'], t('shortcuts.palette')],
    [['/'], t('shortcuts.search')],
    [['U'], t('shortcuts.upload')],
    [['G', 'D'], t('nav.dashboard')],
    [['G', 'L'], t('nav.library')],
    [['G', 'T'], t('nav.tools')],
    [['G', 'J'], t('nav.jobs')],
    [['G', 'W'], t('nav.workflows')],
    [['G', 'S'], t('nav.settings')],
    [['?'], t('shortcuts.help')],
  ];
  return (
    <Dialog
      open={open}
      onClose={onClose}
      title={t('shortcuts.title')}
      size="sm"
      footer={
        <Button variant="ghost" onClick={onClose}>
          {t('common.close')}
        </Button>
      }
    >
      <ul className="divide-y divide-line text-sm">
        {rows.map(([keys, label]) => (
          <li key={label + keys.join()} className="flex items-center justify-between gap-3 py-2">
            <span>{label}</span>
            <span className="flex items-center gap-1">
              {keys.map((key, index) => (
                <kbd
                  key={`${key}-${index}`}
                  className="min-w-6 rounded border border-line bg-surface-2 px-1.5 py-0.5 text-center font-sans text-xs"
                >
                  {key}
                </kbd>
              ))}
            </span>
          </li>
        ))}
      </ul>
    </Dialog>
  );
}
