import {
  ApplicationConfig,
  provideBrowserGlobalErrorListeners,
  provideZoneChangeDetection,
} from '@angular/core';
import { provideRouter, withInMemoryScrolling } from '@angular/router';
import { routes } from './app.routes';
import { buildDocsRepositoryConfig } from './docs/docs-build';
import { DOCS_REPOSITORY_CONFIG } from './docs/docs.repository';

export const appConfig: ApplicationConfig = {
  providers: [
    { provide: DOCS_REPOSITORY_CONFIG, useValue: buildDocsRepositoryConfig() },
    provideBrowserGlobalErrorListeners(),
    provideZoneChangeDetection({ eventCoalescing: true }),
    provideRouter(
      routes,
      withInMemoryScrolling({
        anchorScrolling: 'enabled',
        scrollPositionRestoration: 'enabled',
      }),
    ),
  ],
};
