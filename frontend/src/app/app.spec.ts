import { TestBed } from '@angular/core/testing';
import { Router, provideRouter } from '@angular/router';
import { App } from './app';
import { routes } from './app.routes';
import { NAV_LINKS } from './content';

describe('App shell', () => {
  beforeEach(async () => {
    await TestBed.configureTestingModule({
      imports: [App],
      providers: [provideRouter(routes)],
    }).compileComponents();
  });

  function render(): {
    fixture: ReturnType<typeof TestBed.createComponent<App>>;
    element: HTMLElement;
  } {
    const fixture = TestBed.createComponent(App);
    fixture.detectChanges();
    return { fixture, element: fixture.nativeElement as HTMLElement };
  }

  function pressEscape(): void {
    document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
  }

  it('renders the primary navigation, router outlet, and footer', () => {
    const { element } = render();

    expect(element.querySelectorAll('.site-nav a').length).toBe(NAV_LINKS.length + 1);
    expect(element.querySelector('router-outlet')).toBeTruthy();
    expect(element.querySelector('.footer-links a[href="/documentation"]')).toBeTruthy();
  });

  it('renders Documentation after Get started in the navbar', () => {
    const { element } = render();
    const labels = [
      ...element.querySelectorAll<HTMLAnchorElement>('.site-nav a:not(.nav-github)'),
    ].map((link) => link.textContent?.trim());

    expect(labels).toEqual([
      'Overview',
      'Capabilities',
      'Roadmap',
      'Get started',
      'Documentation',
    ]);
  });

  it('toggles the mobile navigation and closes it from a link', () => {
    const { fixture, element } = render();
    const toggle = element.querySelector<HTMLButtonElement>('.nav-toggle');
    const nav = element.querySelector<HTMLElement>('.site-nav');

    expect(toggle?.getAttribute('aria-expanded')).toBe('false');

    toggle?.click();
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('true');
    expect(nav?.classList.contains('is-open')).toBeTrue();

    element.querySelector<HTMLAnchorElement>('.site-nav a[href="/documentation"]')?.click();
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('false');
    expect(nav?.classList.contains('is-open')).toBeFalse();
  });

  it('moves focus into the panel when the mobile navigation opens', () => {
    const { fixture, element } = render();
    const toggle = element.querySelector<HTMLButtonElement>('.nav-toggle');
    const firstLink = element.querySelector<HTMLAnchorElement>('.site-nav a');

    toggle?.click();
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('true');
    expect(document.activeElement).toBe(firstLink);
  });

  it('closes the mobile navigation on Escape and returns focus to the toggle', () => {
    const { fixture, element } = render();
    const toggle = element.querySelector<HTMLButtonElement>('.nav-toggle');
    const nav = element.querySelector<HTMLElement>('.site-nav');

    toggle?.click();
    fixture.detectChanges();
    expect(document.activeElement).toBe(element.querySelector('.site-nav a'));

    pressEscape();
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('false');
    expect(nav?.classList.contains('is-open')).toBeFalse();
    expect(document.activeElement).toBe(toggle);
  });

  it('closes the mobile navigation on a backdrop click and returns focus to the toggle', () => {
    const { fixture, element } = render();
    const toggle = element.querySelector<HTMLButtonElement>('.nav-toggle');
    const nav = element.querySelector<HTMLElement>('.site-nav');

    toggle?.click();
    fixture.detectChanges();

    element.querySelector<HTMLElement>('main')?.click();
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('false');
    expect(nav?.classList.contains('is-open')).toBeFalse();
    expect(document.activeElement).toBe(toggle);
  });

  it('closes the mobile navigation on a route change without leaving focus in the panel', async () => {
    const { fixture, element } = render();
    const toggle = element.querySelector<HTMLButtonElement>('.nav-toggle');
    const nav = element.querySelector<HTMLElement>('.site-nav');

    toggle?.click();
    fixture.detectChanges();
    expect(nav?.contains(document.activeElement)).toBeTrue();

    await TestBed.inject(Router).navigateByUrl('/documentation');
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('false');
    expect(nav?.classList.contains('is-open')).toBeFalse();
    expect(nav?.contains(document.activeElement)).toBeFalse();
    expect(document.activeElement).toBe(toggle);
  });

  it('leaves focus alone when Escape is pressed while the navigation is closed', () => {
    const { fixture, element } = render();
    const toggle = element.querySelector<HTMLButtonElement>('.nav-toggle');
    const footerLink = element.querySelector<HTMLAnchorElement>('.footer-links a');

    footerLink?.focus();
    expect(document.activeElement).toBe(footerLink);

    pressEscape();
    fixture.detectChanges();

    expect(toggle?.getAttribute('aria-expanded')).toBe('false');
    expect(document.activeElement).toBe(footerLink);
  });
});
