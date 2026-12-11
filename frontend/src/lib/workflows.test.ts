import { describe, expect, it } from 'vitest';
import {
  defaultParams,
  getParam,
  setParam,
  workflowFields,
  workflowKinds,
  workflowTemplates,
} from './workflows';

describe('workflow catalog', () => {
  it('uses supported step kinds and non-empty templates', () => {
    const kinds = new Set<string>(workflowKinds);
    for (const template of workflowTemplates) {
      expect(template.steps.length).toBeGreaterThan(0);
      for (const step of template.steps) {
        expect(kinds.has(step.kind)).toBe(true);
        expect(['each', 'combined']).toContain(step.mode);
        expect(step.params).toBeTypeOf('object');
      }
    }
  });

  it('assigns defaults and field schemas to every supported kind', () => {
    for (const kind of workflowKinds) {
      expect(defaultParams(kind)).toBeTypeOf('object');
      expect(Array.isArray(workflowFields(kind))).toBe(true);
    }
  });

  it('reads and writes nested metadata parameters', () => {
    const params = setParam({ metadata: { title: 'Old' } }, 'metadata.title', 'New');
    expect(getParam(params, 'metadata.title')).toBe('New');
    expect(getParam(params, 'metadata.missing')).toBeUndefined();
  });
});
