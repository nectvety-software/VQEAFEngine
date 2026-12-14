/* qeaf_samples.h - starter file text, one per supported language. */
#ifndef QEAF_SAMPLES_H
#define QEAF_SAMPLES_H

extern const char qeaf_sample_python[];
extern const char qeaf_sample_c[];
extern const char qeaf_sample_html[];
extern const char qeaf_sample_css[];
extern const char qeaf_sample_js[];
extern const char qeaf_sample_rs[];

/* 0..5 in tab order; anything else returns "". */
const char *qeaf_sample_at(int index);

/* The demo text for a language (QEAF_LANG_*), or "" for an unknown one.
 * Used to decide whether a file is still the shipped demo, which is the only
 * case where the expected output below may be shown. */
const char *qeaf_sample_for_lang(int lang);

/* Starter file for a new project, and the tab label/extension that goes with
 * it. Short on purpose: a new project should open on something you can build
 * on, not on the demo. */
const char *qeaf_sample_template(int lang);
const char *qeaf_template_name(int lang);
const char *qeaf_template_ext(int lang);

/* Expected stdout of the unmodified demo, or "" when the language has no
 * console output (HTML, CSS). This is a canned string, which is why the UI
 * labels it DEMO and only shows it when the file still matches the demo. */
const char *qeaf_sample_output(int lang);

#endif /* QEAF_SAMPLES_H */
