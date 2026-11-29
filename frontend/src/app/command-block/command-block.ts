import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  computed,
  inject,
  input,
  signal,
} from '@angular/core';

type CopyStatus = 'idle' | 'copied' | 'failed';

const COPY_FEEDBACK: Record<CopyStatus, { label: string; announcement: string }> = {
  idle: { label: 'Copy', announcement: '' },
  copied: { label: 'Copied', announcement: 'Command copied to clipboard.' },
  failed: {
    label: 'Copy failed',
    announcement: 'Copy failed. Select the command text and copy it manually.',
  },
};

const COPY_FEEDBACK_MS = 2000;

@Component({
  selector: 'app-command-block',
  templateUrl: './command-block.html',
  styleUrl: './command-block.scss',
  changeDetection: ChangeDetectionStrategy.OnPush,
})
export class CommandBlock {
  readonly label = input.required<string>();
  readonly code = input.required<string>();
  readonly note = input('');

  protected readonly status = signal<CopyStatus>('idle');
  protected readonly feedback = computed(() => COPY_FEEDBACK[this.status()]);

  private resetTimer: ReturnType<typeof setTimeout> | null = null;
  private readonly destroyRef = inject(DestroyRef);

  constructor() {
    this.destroyRef.onDestroy(() => this.clearResetTimer());
  }

  protected async copy(event?: Event): Promise<void> {
    const trigger = this.triggerOf(event);
    const copied = await this.writeText(this.code(), trigger);
    this.status.set(copied ? 'copied' : 'failed');
    this.clearResetTimer();
    if (copied) {
      this.resetTimer = setTimeout(() => this.status.set('idle'), COPY_FEEDBACK_MS);
    }
  }

  private async writeText(text: string, trigger: HTMLElement | null): Promise<boolean> {
    if (typeof navigator.clipboard?.writeText === 'function') {
      try {
        await navigator.clipboard.writeText(text);
        return true;
      } catch {
        return this.writeTextViaSelection(text, trigger);
      }
    }
    return this.writeTextViaSelection(text, trigger);
  }

  private writeTextViaSelection(text: string, trigger: HTMLElement | null): boolean {
    const selection = document.getSelection();
    const ranges = selection
      ? Array.from({ length: selection.rangeCount }, (_, index) =>
          selection.getRangeAt(index).cloneRange(),
        )
      : [];
    const textarea = document.createElement('textarea');

    textarea.value = text;
    textarea.readOnly = true;
    textarea.tabIndex = -1;
    textarea.setAttribute('aria-hidden', 'true');
    textarea.style.position = 'fixed';
    textarea.style.top = '0';
    textarea.style.left = '0';
    textarea.style.width = '1px';
    textarea.style.height = '1px';
    textarea.style.opacity = '0';
    textarea.style.pointerEvents = 'none';
    document.body.appendChild(textarea);

    let copied = false;
    try {
      textarea.focus({ preventScroll: true });
      textarea.select();
      textarea.setSelectionRange(0, text.length);
      copied = typeof document.execCommand === 'function' && document.execCommand('copy');
    } catch {
      copied = false;
    } finally {
      textarea.remove();
      this.restoreFocus(trigger);
      if (selection) {
        selection.removeAllRanges();
        ranges.forEach((range) => selection.addRange(range));
      }
    }

    return copied;
  }

  private triggerOf(event?: Event): HTMLElement | null {
    const currentTarget = event?.currentTarget;
    if (currentTarget instanceof HTMLElement) {
      return currentTarget;
    }
    return document.activeElement instanceof HTMLElement ? document.activeElement : null;
  }

  private restoreFocus(trigger: HTMLElement | null): void {
    if (trigger?.isConnected) {
      trigger.focus({ preventScroll: true });
    }
  }

  private clearResetTimer(): void {
    if (this.resetTimer !== null) {
      clearTimeout(this.resetTimer);
      this.resetTimer = null;
    }
  }
}
