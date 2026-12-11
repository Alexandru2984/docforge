import type { WorkflowStep } from './types';

export type WorkflowFieldType = 'text' | 'textarea' | 'number' | 'select' | 'checkbox' | 'json';

export interface WorkflowField {
  key: string;
  labelKey: string;
  type: WorkflowFieldType;
  options?: Array<{ value: string; labelKey: string }>;
  min?: number;
  max?: number;
  step?: number;
  hintKey?: string;
}

export interface WorkflowTemplate {
  id: string;
  nameKey: string;
  descriptionKey: string;
  steps: WorkflowStep[];
}

export const workflowKinds = [
  'ocr',
  'rotate_pages',
  'reverse_pages',
  'remove_blank',
  'compress',
  'watermark',
  'page_numbers',
  'metadata_edit',
  'metadata_strip',
  'sanitize',
  'crop_pages',
  'nup',
  'booklet',
  'insert_blank',
  'extract_pages',
  'remove_pages',
  'reorder_pages',
  'fill_forms',
  'flatten_forms',
  'repair_pdf',
  'linearize_pdf',
  'pdfa',
  'organize',
  'office_to_pdf',
  'merge',
  'images_to_pdf',
] as const;

export function defaultParams(kind: string): Record<string, unknown> {
  switch (kind) {
    case 'ocr':
      return { language: 'ron+eng', mode: 'skip', deskew: false, rotate_pages: false };
    case 'rotate_pages':
      return { angle: 90, pages: '1-z' };
    case 'compress':
      return { preset: 'balanced', dpi: 150, quality: 80 };
    case 'watermark':
      return { text: 'DRAFT', opacity: 25, rotation: 45, fontSize: 48 };
    case 'page_numbers':
      return { text: 'Page {n} of {total}', position: 'bottom-center', fontSize: 10, start: 1 };
    case 'metadata_edit':
      return { metadata: { title: '', author: '', subject: '', keywords: '' } };
    case 'sanitize':
      return { remove_forms: false, remove_annotations: false };
    case 'crop_pages':
      return { margin_mm: 10, pages: '1-z' };
    case 'nup':
      return { cols: 2, rows: 2, page_size: 'a4', landscape: true, margin_mm: 8, gap_mm: 6 };
    case 'booklet':
      return { page_size: 'a4' };
    case 'insert_blank':
      return { after_page: 0, count: 1 };
    case 'extract_pages':
    case 'remove_pages':
      return { pages: '1-z' };
    case 'reorder_pages':
      return { order: [] };
    case 'fill_forms':
      return { values: {} };
    case 'organize':
      return { pages: [] };
    case 'pdfa':
      return { profile: '2b' };
    case 'images_to_pdf':
      return { page_size: 'a4', margin_mm: 0 };
    default:
      return {};
  }
}

export function workflowFields(kind: string): WorkflowField[] {
  switch (kind) {
    case 'ocr':
      return [
        {
          key: 'language',
          labelKey: 'tool.language',
          type: 'select',
          options: [
            { value: 'ron+eng', labelKey: 'workflow.langRonEng' },
            { value: 'ron', labelKey: 'workflow.langRon' },
            { value: 'eng', labelKey: 'workflow.langEng' },
            { value: 'deu', labelKey: 'workflow.langDeu' },
            { value: 'fra', labelKey: 'workflow.langFra' },
            { value: 'spa', labelKey: 'workflow.langSpa' },
            { value: 'ita', labelKey: 'workflow.langIta' },
            { value: 'nld', labelKey: 'workflow.langNld' },
            { value: 'por', labelKey: 'workflow.langPor' },
          ],
        },
        {
          key: 'mode',
          labelKey: 'tool.ocrMode',
          type: 'select',
          options: [
            { value: 'skip', labelKey: 'tool.ocrSkip' },
            { value: 'redo', labelKey: 'tool.ocrRedo' },
            { value: 'force', labelKey: 'tool.ocrForce' },
          ],
        },
        { key: 'deskew', labelKey: 'tool.deskew', type: 'checkbox' },
        { key: 'rotate_pages', labelKey: 'tool.rotatePages', type: 'checkbox' },
      ];
    case 'rotate_pages':
      return [
        {
          key: 'angle',
          labelKey: 'tool.rotateAngle',
          type: 'select',
          options: [
            { value: '90', labelKey: 'workflow.angle90' },
            { value: '180', labelKey: 'workflow.angle180' },
            { value: '270', labelKey: 'workflow.angle270' },
          ],
        },
        { key: 'pages', labelKey: 'tool.pages', type: 'text' },
      ];
    case 'compress':
      return [
        {
          key: 'preset',
          labelKey: 'tool.preset',
          type: 'select',
          options: [
            { value: 'lossless', labelKey: 'tool.presetLossless' },
            { value: 'balanced', labelKey: 'tool.presetBalanced' },
            { value: 'high', labelKey: 'tool.presetHigh' },
          ],
        },
        { key: 'dpi', labelKey: 'tool.dpi', type: 'number', min: 72, max: 600 },
        { key: 'quality', labelKey: 'tool.quality', type: 'number', min: 10, max: 100 },
      ];
    case 'watermark':
      return [
        { key: 'text', labelKey: 'tool.watermarkText', type: 'text' },
        { key: 'opacity', labelKey: 'tool.watermarkOpacity', type: 'number', min: 1, max: 100 },
        { key: 'rotation', labelKey: 'tool.watermarkAngle', type: 'number', min: -90, max: 90 },
        { key: 'fontSize', labelKey: 'tool.fontSize', type: 'number', min: 6, max: 200 },
      ];
    case 'page_numbers':
      return [
        { key: 'text', labelKey: 'tool.pageNumberText', type: 'text' },
        {
          key: 'position',
          labelKey: 'tool.position',
          type: 'select',
          options: [
            { value: 'bottom-center', labelKey: 'tool.bottomCenter' },
            { value: 'bottom-left', labelKey: 'tool.bottomLeft' },
            { value: 'bottom-right', labelKey: 'tool.bottomRight' },
            { value: 'top-center', labelKey: 'tool.topCenter' },
            { value: 'top-left', labelKey: 'tool.topLeft' },
            { value: 'top-right', labelKey: 'tool.topRight' },
          ],
        },
        { key: 'fontSize', labelKey: 'tool.fontSize', type: 'number', min: 6, max: 72 },
        { key: 'start', labelKey: 'tool.startAt', type: 'number', min: 0, max: 100000 },
      ];
    case 'metadata_edit':
      return [
        { key: 'metadata.title', labelKey: 'tool.metaTitle', type: 'text' },
        { key: 'metadata.author', labelKey: 'tool.metaAuthor', type: 'text' },
        { key: 'metadata.subject', labelKey: 'tool.metaSubject', type: 'text' },
        { key: 'metadata.keywords', labelKey: 'tool.metaKeywords', type: 'text' },
      ];
    case 'sanitize':
      return [
        { key: 'remove_forms', labelKey: 'tool.removeForms', type: 'checkbox' },
        { key: 'remove_annotations', labelKey: 'tool.removeAnnotations', type: 'checkbox' },
      ];
    case 'crop_pages':
      return [
        { key: 'margin_mm', labelKey: 'tool.cropMargin', type: 'number', min: 1, max: 200 },
        { key: 'pages', labelKey: 'tool.cropPages', type: 'text' },
      ];
    case 'nup':
      return [
        { key: 'cols', labelKey: 'tool.columns', type: 'number', min: 1, max: 4 },
        { key: 'rows', labelKey: 'tool.rows', type: 'number', min: 1, max: 4 },
        {
          key: 'page_size',
          labelKey: 'tool.pageSize',
          type: 'select',
          options: [
            { value: 'a4', labelKey: 'workflow.a4' },
            { value: 'letter', labelKey: 'workflow.letter' },
            { value: 'auto', labelKey: 'tool.auto' },
          ],
        },
        { key: 'landscape', labelKey: 'tool.landscape', type: 'checkbox' },
        { key: 'margin_mm', labelKey: 'tool.margin', type: 'number', min: 0, max: 50 },
        { key: 'gap_mm', labelKey: 'tool.gap', type: 'number', min: 0, max: 50 },
      ];
    case 'booklet':
      return [
        {
          key: 'page_size',
          labelKey: 'tool.pageSize',
          type: 'select',
          options: [
            { value: 'a4', labelKey: 'workflow.a4' },
            { value: 'letter', labelKey: 'workflow.letter' },
          ],
        },
      ];
    case 'insert_blank':
      return [
        { key: 'after_page', labelKey: 'tool.blankAfter', type: 'number', min: 0, max: 5000 },
        { key: 'count', labelKey: 'tool.blankCount', type: 'number', min: 1, max: 20 },
      ];
    case 'extract_pages':
    case 'remove_pages':
      return [{ key: 'pages', labelKey: 'tool.pages', type: 'text' }];
    case 'reorder_pages':
      return [
        {
          key: 'order',
          labelKey: 'workflow.pageOrder',
          type: 'text',
          hintKey: 'workflow.pageOrderHint',
        },
      ];
    case 'fill_forms':
      return [
        {
          key: 'values',
          labelKey: 'workflow.formValues',
          type: 'json',
          hintKey: 'workflow.formValuesHint',
        },
      ];
    case 'organize':
      return [
        {
          key: 'pages',
          labelKey: 'workflow.organizePlan',
          type: 'json',
          hintKey: 'workflow.organizeHint',
        },
      ];
    case 'pdfa':
      return [
        {
          key: 'profile',
          labelKey: 'tool.pdfaProfile',
          type: 'select',
          options: [
            { value: '2b', labelKey: 'workflows.pdfa2b' },
            { value: '1b', labelKey: 'workflows.pdfa1b' },
            { value: '3b', labelKey: 'workflows.pdfa3b' },
          ],
        },
      ];
    default:
      return [];
  }
}

export const workflowTemplates: WorkflowTemplate[] = [
  {
    id: 'prepare-scans',
    nameKey: 'workflows.templatePrepScans',
    descriptionKey: 'workflows.templatePrepScansDesc',
    steps: [
      { kind: 'ocr', mode: 'each', params: { language: 'ron+eng', mode: 'skip', deskew: true, rotate_pages: true } },
      { kind: 'remove_blank', mode: 'each', params: {} },
      { kind: 'compress', mode: 'each', params: { preset: 'balanced', dpi: 150, quality: 80 } },
    ],
  },
  {
    id: 'email',
    nameKey: 'workflows.templateEmail',
    descriptionKey: 'workflows.templateEmailDesc',
    steps: [
      { kind: 'merge', mode: 'combined', params: {} },
      { kind: 'compress', mode: 'each', params: { preset: 'high', dpi: 120, quality: 70 } },
    ],
  },
  {
    id: 'merge-number',
    nameKey: 'workflows.templateMergeNumber',
    descriptionKey: 'workflows.templateMergeNumberDesc',
    steps: [
      { kind: 'merge', mode: 'combined', params: {} },
      { kind: 'page_numbers', mode: 'each', params: { text: 'Page {n} of {total}', position: 'bottom-center', fontSize: 10, start: 1 } },
    ],
  },
  {
    id: 'compress-batch',
    nameKey: 'workflows.templateCompressBatch',
    descriptionKey: 'workflows.templateCompressBatchDesc',
    steps: [
      { kind: 'compress', mode: 'each', params: { preset: 'balanced', dpi: 150, quality: 80 } },
    ],
  },
  {
    id: 'strip-metadata',
    nameKey: 'workflows.templateStripMetadata',
    descriptionKey: 'workflows.templateStripMetadataDesc',
    steps: [{ kind: 'metadata_strip', mode: 'each', params: {} }],
  },
  {
    id: 'archive',
    nameKey: 'workflows.templateArchive',
    descriptionKey: 'workflows.templateArchiveDesc',
    steps: [
      { kind: 'ocr', mode: 'each', params: { language: 'ron+eng', mode: 'skip', deskew: true } },
      { kind: 'metadata_strip', mode: 'each', params: {} },
      { kind: 'compress', mode: 'each', params: { preset: 'lossless', dpi: 150, quality: 85 } },
    ],
  },
  {
    id: 'print-booklet',
    nameKey: 'workflows.templateBooklet',
    descriptionKey: 'workflows.templateBookletDesc',
    steps: [
      { kind: 'merge', mode: 'combined', params: {} },
      { kind: 'booklet', mode: 'each', params: { page_size: 'a4' } },
    ],
  },
  {
    id: 'office-merge',
    nameKey: 'workflows.templateOfficeMerge',
    descriptionKey: 'workflows.templateOfficeMergeDesc',
    steps: [
      { kind: 'office_to_pdf', mode: 'each', params: {} },
      { kind: 'merge', mode: 'combined', params: {} },
    ],
  },
  {
    id: 'searchable',
    nameKey: 'workflows.templateSearchable',
    descriptionKey: 'workflows.templateSearchableDesc',
    steps: [
      { kind: 'ocr', mode: 'each', params: { language: 'ron+eng', mode: 'skip', deskew: true, rotate_pages: true } },
      { kind: 'compress', mode: 'each', params: { preset: 'balanced', dpi: 150, quality: 80 } },
    ],
  },
];

export function getParam(params: Record<string, unknown>, key: string): unknown {
  if (!key.includes('.')) return params[key];
  let value: unknown = params;
  for (const part of key.split('.')) {
    if (!value || typeof value !== 'object') return undefined;
    value = (value as Record<string, unknown>)[part];
  }
  return value;
}

export function setParam(
  params: Record<string, unknown>,
  key: string,
  value: unknown,
): Record<string, unknown> {
  if (!key.includes('.')) return { ...params, [key]: value };
  const [head, ...rest] = key.split('.');
  const child =
    params[head] && typeof params[head] === 'object'
      ? { ...(params[head] as Record<string, unknown>) }
      : {};
  return {
    ...params,
    [head]: setParam(child, rest.join('.'), value),
  };
}
