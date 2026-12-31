/* Included in every file by build.sh. RHEL 9 has glibc 2.34; glibc 2.35 made new versions of these two, which the
 * linker would pick. Ask for the ones from before, which only differ in how they report errors. */
#if defined(__x86_64__)
__asm__ (".symver hypot,hypot@GLIBC_2.2.5\n.symver hypotf,hypotf@GLIBC_2.2.5");
#elif defined(__aarch64__)
__asm__ (".symver hypot,hypot@GLIBC_2.17\n.symver hypotf,hypotf@GLIBC_2.17");
#endif
