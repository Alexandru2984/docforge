import { useEffect, useState } from 'react';
import type { WorkflowStep } from '@/lib/types';
import { getParam, setParam, workflowFields } from '@/lib/workflows';
import { useI18n } from '@/lib/i18n';
import { Checkbox, Field, Input, Select, Textarea } from '@/components/ui';

function FieldControl({
  field,
  params,
  onChange,
}: {
  field: ReturnType<typeof workflowFields>[number];
  params: Record<string, unknown>;
  onChange: (params: Record<string, unknown>) => void;
}) {
  const { t } = useI18n();
  const raw = getParam(params, field.key);
  const [draft, setDraft] = useState<string>(() =>
    field.type === 'json'
      ? JSON.stringify(raw ?? {}, null, 2)
      : field.key === 'order' && Array.isArray(raw)
        ? raw.join(', ')
        : String(raw ?? ''),
  );
  const [jsonInvalid, setJsonInvalid] = useState(false);

  useEffect(() => {
    if (field.type === 'json') {
      if (raw !== undefined && typeof raw !== 'string') {
        const next = JSON.stringify(raw, null, 2);
        setDraft((current) => {
          try {
            return JSON.stringify(JSON.parse(current)) === JSON.stringify(raw) ? current : next;
          } catch {
            return current;
          }
        });
      }
    } else if (field.key === 'order') {
      const formatted = Array.isArray(raw) ? raw.join(', ') : String(raw ?? '');
      setDraft((current) => {
        const parsedCurrent = current
          .split(',')
          .map((item) => Number(item.trim()))
          .filter((item) => Number.isInteger(item) && item > 0)
          .join(', ');
        return parsedCurrent === formatted ? current : formatted;
      });
    }
  }, [field.type, field.key, raw]);

  if (field.type === 'checkbox') {
    return (
      <Checkbox
        checked={Boolean(raw)}
        onChange={(checked) => onChange(setParam(params, field.key, checked))}
        label={t(field.labelKey)}
      />
    );
  }
  const label = t(field.labelKey);
  if (field.type === 'select') {
    return (
      <Field label={label}>
        <Select
          value={String(raw ?? field.options?.[0]?.value ?? '')}
          onChange={(event) =>
            onChange(setParam(params, field.key, event.target.value))
          }
        >
          {(field.options ?? []).map((option) => (
            <option key={option.value} value={option.value}>
              {t(option.labelKey)}
            </option>
          ))}
        </Select>
      </Field>
    );
  }
  if (field.type === 'textarea' || field.type === 'json') {
    const value = field.type === 'json' ? draft : String(raw ?? '');
    return (
      <Field
        label={label}
        hint={field.hintKey ? t(field.hintKey) : undefined}
        error={field.type === 'json' && jsonInvalid ? t('error.invalidJson') : undefined}
      >
        <Textarea
          rows={field.type === 'json' ? 6 : 3}
          value={value}
          onChange={(event) => {
            const text = event.target.value;
            if (field.type === 'json') {
              setDraft(text);
              try {
                const parsed = JSON.parse(text);
                setJsonInvalid(false);
                onChange(setParam(params, field.key, parsed));
              } catch {
                setJsonInvalid(true);
              }
            } else {
              onChange(setParam(params, field.key, text));
            }
          }}
          className="font-mono text-xs"
        />
      </Field>
    );
  }
  if (field.type === 'number') {
    return (
      <Field label={label} hint={field.hintKey ? t(field.hintKey) : undefined}>
        <Input
          type="number"
          min={field.min}
          max={field.max}
          step={field.step ?? 1}
          value={raw === undefined || raw === '' ? '' : Number(raw)}
          onChange={(event) => {
            const val = event.target.value;
            onChange(setParam(params, field.key, val === '' ? '' : Number(val)));
          }}
        />
      </Field>
    );
  }
  const value = field.key === 'order' ? draft : String(raw ?? '');
  return (
    <Field label={label} hint={field.hintKey ? t(field.hintKey) : undefined}>
      <Input
        value={value}
        onChange={(event) => {
          const text = event.target.value;
          if (field.key === 'order') {
            setDraft(text);
            const order = text
              .split(',')
              .map((item) => Number(item.trim()))
              .filter((item) => Number.isInteger(item) && item > 0);
            onChange(setParam(params, field.key, order));
          } else {
            onChange(setParam(params, field.key, text));
          }
        }}
      />
    </Field>
  );
}

export function WorkflowStepFields({
  step,
  onChange,
}: {
  step: WorkflowStep;
  onChange: (params: Record<string, unknown>) => void;
}) {
  return (
    <div className="grid gap-3 sm:grid-cols-2 lg:grid-cols-3">
      {workflowFields(step.kind).map((field) => (
        <FieldControl
          key={field.key}
          field={field}
          params={step.params}
          onChange={onChange}
        />
      ))}
    </div>
  );
}

export function ParamFields({
  kind,
  params,
  onChange,
}: {
  kind: string;
  params: Record<string, unknown>;
  onChange: (params: Record<string, unknown>) => void;
}) {
  return (
    <div className="grid gap-3 sm:grid-cols-2 lg:grid-cols-3">
      {workflowFields(kind).map((field) => (
        <FieldControl
          key={field.key}
          field={field}
          params={params}
          onChange={onChange}
        />
      ))}
    </div>
  );
}
