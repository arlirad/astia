import { TestBed } from '@angular/core/testing';
import { CommandBlock } from './command-block';

describe('CommandBlock', () => {
  const clipboardDescriptor = Object.getOwnPropertyDescriptor(navigator, 'clipboard');

  beforeEach(async () => {
    await TestBed.configureTestingModule({
      imports: [CommandBlock],
    }).compileComponents();
  });

  afterEach(() => {
    if (clipboardDescriptor) {
      Object.defineProperty(navigator, 'clipboard', clipboardDescriptor);
    } else {
      delete (navigator as { clipboard?: unknown }).clipboard;
    }
  });

  function setClipboard(clipboard: { writeText: jasmine.Spy } | undefined): void {
    Object.defineProperty(navigator, 'clipboard', {
      configurable: true,
      value: clipboard,
    });
  }

  function render(
    label = 'Build the kernel',
    code = 'cmake --build build',
    note = '',
  ): {
    fixture: ReturnType<typeof TestBed.createComponent<CommandBlock>>;
    element: HTMLElement;
  } {
    const fixture = TestBed.createComponent(CommandBlock);
    fixture.componentRef.setInput('label', label);
    fixture.componentRef.setInput('code', code);
    fixture.componentRef.setInput('note', note);
    fixture.detectChanges();
    return { fixture, element: fixture.nativeElement as HTMLElement };
  }

  async function clickCopy(
    fixture: ReturnType<typeof TestBed.createComponent<CommandBlock>>,
    button: HTMLButtonElement,
  ): Promise<void> {
    button.click();
    for (let tick = 0; tick < 8; tick += 1) {
      await Promise.resolve();
    }
    fixture.detectChanges();
  }

  function copyButton(element: HTMLElement): HTMLButtonElement {
    const button = element.querySelector<HTMLButtonElement>('.command-copy');
    if (!button) {
      throw new Error('copy button not rendered');
    }
    return button;
  }

  it('renders its label, command, and optional note', () => {
    const { element } = render(
      'Boot the kernel',
      './kernel/scripts/run-qemu.sh',
      'Serial console.',
    );

    expect(element.querySelector('.command-label')?.textContent).toContain('Boot the kernel');
    expect(element.querySelector('pre code')?.textContent).toContain(
      './kernel/scripts/run-qemu.sh',
    );
    expect(element.querySelector('.command-note')?.textContent).toContain('Serial console.');
  });

  it('omits the note when none is provided', () => {
    const { element } = render();

    expect(element.querySelector('.command-note')).toBeNull();
  });

  it('uses the Clipboard API when it is available', async () => {
    const command = 'cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build';
    const writeText = jasmine.createSpy('writeText').and.resolveTo();
    setClipboard({ writeText });
    const execCommand = spyOn(document, 'execCommand');

    const { fixture, element } = render('Build', command);
    const button = copyButton(element);
    await clickCopy(fixture, button);

    expect(writeText).toHaveBeenCalledOnceWith(command);
    expect(execCommand).not.toHaveBeenCalled();
    expect(button.textContent).toContain('Copied');
    expect(element.querySelector('.visually-hidden')?.textContent).toContain(
      'Command copied to clipboard.',
    );
  });

  it('falls back to selecting a hidden textarea when the Clipboard API is absent', async () => {
    const command = 'python3 tools/astia-build.py --target riscv64';
    setClipboard(undefined);
    const selections: { value: string; start: number; end: number }[] = [];
    const execCommand = spyOn(document, 'execCommand').and.callFake(() => {
      const active = document.activeElement;
      if (active instanceof HTMLTextAreaElement) {
        selections.push({
          value: active.value,
          start: active.selectionStart,
          end: active.selectionEnd,
        });
      }
      return true;
    });

    const { fixture, element } = render('Build', command);
    const button = copyButton(element);
    await clickCopy(fixture, button);

    expect(execCommand).toHaveBeenCalledOnceWith('copy');
    expect(selections).toEqual([{ value: command, start: 0, end: command.length }]);
    expect(document.querySelector('textarea')).toBeNull();
    expect(button.textContent).toContain('Copied');
  });

  it('falls back to the selection path when the Clipboard API rejects', async () => {
    const command = './kernel/scripts/run-qemu.sh';
    const writeText = jasmine.createSpy('writeText').and.rejectWith(new Error('denied'));
    setClipboard({ writeText });
    const execCommand = spyOn(document, 'execCommand').and.returnValue(true);

    const { fixture, element } = render('Boot', command);
    const button = copyButton(element);
    await clickCopy(fixture, button);

    expect(writeText).toHaveBeenCalledOnceWith(command);
    expect(execCommand).toHaveBeenCalledOnceWith('copy');
    expect(button.textContent).toContain('Copied');
  });

  it('reports failure without a false success when every copy path fails', async () => {
    const writeText = jasmine.createSpy('writeText').and.rejectWith(new Error('denied'));
    setClipboard({ writeText });
    spyOn(document, 'execCommand').and.returnValue(false);

    const { fixture, element } = render('Boot', './run');
    const button = copyButton(element);
    await clickCopy(fixture, button);

    expect(button.textContent).toContain('Copy failed');
    expect(button.textContent).not.toContain('Copied');
    expect(button.classList).toContain('command-copy-failed');
    expect(element.querySelector('.visually-hidden')?.textContent).toContain('Copy failed');
  });

  it('reports failure when the Clipboard API is absent and the selection copy fails', async () => {
    setClipboard(undefined);
    spyOn(document, 'execCommand').and.returnValue(false);

    const { fixture, element } = render('Boot', './run');
    const button = copyButton(element);
    await clickCopy(fixture, button);

    expect(button.textContent).toContain('Copy failed');
    expect(button.textContent).not.toContain('Copied');
  });

  it('restores focus to the triggering button after the selection fallback', async () => {
    setClipboard(undefined);
    spyOn(document, 'execCommand').and.returnValue(true);

    const { fixture, element } = render('Boot', './run');
    const button = copyButton(element);
    button.focus();
    expect(document.activeElement).toBe(button);

    await clickCopy(fixture, button);

    expect(document.activeElement).toBe(button);
  });
});
