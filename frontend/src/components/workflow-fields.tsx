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
    const value =
      field.type === 'json'
        ? JSON.stringify(raw ?? {}, null, 2)
        : String(raw ?? '');
    return (
      <Field label={label} hint={field.hintKey ? t(field.hintKey) : undefined}>
        <Textarea
          rows={field.type === 'json' ? 6 : 3}
          value={value}
          onChange={(event) => {
            if (field.type === 'json') {
              try {
                onChange(
                  setParam(params, field.key, JSON.parse(event.target.value)),
                );
              } catch {
                onChange(setParam(params, field.key, event.target.value));
              }
            } else {
              onChange(setParam(params, field.key, event.target.value));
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
          value={Number(raw ?? 0)}
          onChange={(event) =>
            onChange(
              setParam(params, field.key, Number(event.target.value) || 0),
            )
          }
        />
      </Field>
    );
  }
  const value =
    field.key === 'order' && Array.isArray(raw) ? raw.join(', ') : String(raw ?? '');
  return (
    <Field label={label} hint={field.hintKey ? t(field.hintKey) : undefined}>
      <Input
        value={value}
        onChange={(event) => {
          if (field.key === 'order') {
            const order = event.target.value
              .split(',')
              .map((item) => Number(item.trim()))
              .filter((item) => Number.isInteger(item) && item > 0);
            onChange(setParam(params, field.key, order));
          } else {
            onChange(setParam(params, field.key, event.target.value));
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
