import {
  ChangeDetectionStrategy,
  ChangeDetectorRef,
  Component,
  DestroyRef,
  ElementRef,
  HostListener,
  inject,
  signal,
  viewChild,
} from '@angular/core';
import { takeUntilDestroyed } from '@angular/core/rxjs-interop';
import { NavigationEnd, Router, RouterLink, RouterOutlet } from '@angular/router';
import { filter } from 'rxjs';
import { GITHUB_URL, ISSUES_URL, LICENSE_URL, NAV_LINKS, README_URL } from './content';

@Component({
  selector: 'app-root',
  imports: [RouterLink, RouterOutlet],
  templateUrl: './app.html',
  styleUrl: './app.scss',
  changeDetection: ChangeDetectionStrategy.OnPush,
})
export class App {
  private readonly router = inject(Router);
  private readonly changeDetector = inject(ChangeDetectorRef);
  private readonly destroyRef = inject(DestroyRef);
  private readonly header = viewChild<ElementRef<HTMLElement>>('siteHeader');
  private readonly navToggle = viewChild<ElementRef<HTMLButtonElement>>('navToggle');
  private readonly navPanel = viewChild<ElementRef<HTMLElement>>('siteNav');

  protected readonly navLinks = NAV_LINKS;
  protected readonly githubUrl = GITHUB_URL;
  protected readonly readmeUrl = README_URL;
  protected readonly issuesUrl = ISSUES_URL;
  protected readonly licenseUrl = LICENSE_URL;
  protected readonly menuOpen = signal(false);

  constructor() {
    this.router.events
      .pipe(
        filter((event): event is NavigationEnd => event instanceof NavigationEnd),
        takeUntilDestroyed(this.destroyRef),
      )
      .subscribe(() => this.onRouteChange());
  }

  protected toggleMenu(): void {
    if (this.menuOpen()) {
      this.closeMenu();
      return;
    }
    this.menuOpen.set(true);
    this.changeDetector.detectChanges();
    this.navPanel()?.nativeElement.querySelector<HTMLElement>('a')?.focus({ preventScroll: true });
  }

  protected closeMenu(): void {
    if (!this.menuOpen()) {
      return;
    }
    this.menuOpen.set(false);
  }

  @HostListener('document:keydown.escape')
  protected onEscape(): void {
    if (!this.menuOpen()) {
      return;
    }
    this.dismissMenu();
  }

  @HostListener('document:click', ['$event'])
  protected onDocumentClick(event: MouseEvent): void {
    if (!this.menuOpen()) {
      return;
    }
    const target = event.target;
    if (!(target instanceof Node) || this.header()?.nativeElement.contains(target)) {
      return;
    }
    this.dismissMenu();
  }

  private dismissMenu(): void {
    this.closeMenu();
    this.navToggle()?.nativeElement.focus({ preventScroll: true });
  }

  private onRouteChange(): void {
    const panel = this.navPanel()?.nativeElement;
    const focusInsidePanel =
      !!panel && document.activeElement instanceof Node && panel.contains(document.activeElement);
    this.closeMenu();
    if (focusInsidePanel) {
      this.navToggle()?.nativeElement.focus({ preventScroll: true });
    }
  }
}
