/*
 * Copyright © 2009  Red Hat, Inc.
 * Copyright © 2009  Keith Stribley
 * Copyright © 2011  Google, Inc.
 *
 *  This is part of HarfBuzz, a text shaping library.
 *
 * Permission is hereby granted, without written agreement and without
 * license or royalty fees, to use, copy, modify, and distribute this
 * software and its documentation for any purpose, provided that the
 * above copyright notice and the following two paragraphs appear in
 * all copies of this software.
 *
 * IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE TO ANY PARTY FOR
 * DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES
 * ARISING OUT OF THE USE OF THIS SOFTWARE AND ITS DOCUMENTATION, EVEN
 * IF THE COPYRIGHT HOLDER HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 *
 * THE COPYRIGHT HOLDER SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING,
 * BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
 * FITNESS FOR A PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS
 * ON AN "AS IS" BASIS, AND THE COPYRIGHT HOLDER HAS NO OBLIGATION TO
 * PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
 *
 * Red Hat Author(s): Behdad Esfahbod
 * Google Author(s): Behdad Esfahbod
 */

#include "hb.hh"

#if defined(HAVE_ICU) || defined(HB_HAVE_ICU_WINDOWS)

#pragma GCC diagnostic push

// https://github.com/harfbuzz/harfbuzz/issues/4915
#pragma GCC diagnostic ignored "-Wredundant-decls"

#include "hb-icu.h"

#include "hb-machinery.hh"

#if defined(HAVE_ICU) /* _HAVE_ICU_ */
#include <unicode/uchar.h>
#include <unicode/unorm2.h>
#include <unicode/ustring.h>
#include <unicode/utf16.h>
#include <unicode/uversion.h>
#elif defined(HB_HAVE_ICU_WINDOWS) && defined(_WIN32)
#if (NTDDI_VERSION >= NTDDI_WIN10_RS3)
#include <icu.h>
#elif (NTDDI_VERSION >= NTDDI_WIN10_RS2)
#include <icucommon.h>
#include <icui18n.h>
#else
#error "Windows SDK does not include ICU-related header files"
#endif
#endif

/* ICU extra semicolon, fixed since 65, https://github.com/unicode-org/icu/commit/480bec3 */
#if U_ICU_VERSION_MAJOR_NUM < 65 && (defined(__GNUC__) || defined(__clang__))
#define HB_ICU_EXTRA_SEMI_IGNORED
#pragma GCC diagnostic ignored "-Wextra-semi-stmt"
#endif

struct hb_icuuc_funcs_t
{
  decltype (&::u_charMirror) u_charMirror;
  decltype (&::u_countChar32) u_countChar32;
  decltype (&::u_getCombiningClass) u_getCombiningClass;
  decltype (&::u_getIntPropertyValue) u_getIntPropertyValue;
  decltype (&::unorm2_composePair) unorm2_composePair;
  decltype (&::unorm2_getNFCInstance) unorm2_getNFCInstance;
  decltype (&::unorm2_getRawDecomposition) unorm2_getRawDecomposition;
  decltype (&::uscript_getCode) uscript_getCode;
  decltype (&::uscript_getScript) uscript_getScript;
  decltype (&::uscript_getShortName) uscript_getShortName;
#if !defined(HAVE_ICU) && defined(HB_HAVE_ICU_WINDOWS) && defined(_WIN32) /* _HAVE_ICU_ */
  HMODULE icuuc;
#endif

  bool init ()
  {
#if !defined(HAVE_ICU) && defined(HB_HAVE_ICU_WINDOWS) && defined(_WIN32) /* _HAVE_ICU_ */
    this->icuuc = LoadLibrary (TEXT ("icu.dll")); /* Windows 10 1903 */
    if (!this->icuuc)
      this->icuuc = LoadLibrary (TEXT ("icuuc.dll")); /* Windows 10 1703 */
    if (!this->icuuc)
      return false;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#define DLL_SYM(MODULE, NAME) NAME = (decltype(&::NAME)) GetProcAddress(MODULE, #NAME)
    DLL_SYM (icuuc, u_charMirror);
    DLL_SYM (icuuc, u_countChar32);
    DLL_SYM (icuuc, u_getCombiningClass);
    DLL_SYM (icuuc, u_getIntPropertyValue);
    DLL_SYM (icuuc, unorm2_composePair);
    DLL_SYM (icuuc, unorm2_getNFCInstance);
    DLL_SYM (icuuc, unorm2_getRawDecomposition);
    DLL_SYM (icuuc, uscript_getCode);
    DLL_SYM (icuuc, uscript_getScript);
    DLL_SYM (icuuc, uscript_getShortName);
#undef DLL_SYM
#pragma GCC diagnostic pop
#else
    this->u_charMirror = &::u_charMirror;
    this->u_countChar32 = &::u_countChar32;
    this->u_getCombiningClass = &::u_getCombiningClass;
    this->u_getIntPropertyValue = &::u_getIntPropertyValue;
    this->unorm2_composePair = &::unorm2_composePair;
    this->unorm2_getNFCInstance = &::unorm2_getNFCInstance;
    this->unorm2_getRawDecomposition = &::unorm2_getRawDecomposition;
    this->uscript_getCode = &::uscript_getCode;
    this->uscript_getScript = &::uscript_getScript;
    this->uscript_getShortName = &::uscript_getShortName;
#endif
    return true;
  }
};

static inline void free_static_icuuc_funcs ();

static struct hb_icuuc_funcs_lazy_loader_t : hb_lazy_loader_t<hb_icuuc_funcs_t,
							      hb_icuuc_funcs_lazy_loader_t>
{
  static hb_icuuc_funcs_t *create ()
  {
    hb_icuuc_funcs_t *funcs = (hb_icuuc_funcs_t *) hb_calloc (1, sizeof (hb_icuuc_funcs_t));
    if (unlikely (!funcs))
      return nullptr;

    if (!funcs->init ())
      return nullptr;

    hb_atexit (free_static_icuuc_funcs);

    return funcs;
  }
  static void destroy (hb_icuuc_funcs_t *p)
  {
    hb_free ((void *) p);
  }
  static hb_icuuc_funcs_t *get_null ()
  {
    return nullptr;
  }
} static_icuuc_funcs;

static inline
void free_static_icuuc_funcs ()
{
  static_icuuc_funcs.free_instance ();
}

static hb_icuuc_funcs_t *
hb_icuuc_get_funcs ()
{
  return static_icuuc_funcs.get_unconst ();
}

#define u_charMirror hb_icuuc_get_funcs()->u_charMirror
#define u_countChar32 hb_icuuc_get_funcs()->u_countChar32
#define u_getCombiningClass hb_icuuc_get_funcs()->u_getCombiningClass
#define u_getIntPropertyValue hb_icuuc_get_funcs()->u_getIntPropertyValue
#define unorm2_composePair hb_icuuc_get_funcs()->unorm2_composePair
#define unorm2_getNFCInstance hb_icuuc_get_funcs()->unorm2_getNFCInstance
#define unorm2_getRawDecomposition hb_icuuc_get_funcs()->unorm2_getRawDecomposition
#define uscript_getCode	hb_icuuc_get_funcs()->uscript_getCode
#define uscript_getScript hb_icuuc_get_funcs()->uscript_getScript
#define uscript_getShortName hb_icuuc_get_funcs()->uscript_getShortName

/**
 * SECTION:hb-icu
 * @title: hb-icu
 * @short_description: ICU integration
 * @include: hb-icu.h
 *
 * Functions for using HarfBuzz with the International Components for Unicode
 * (ICU) library. HarfBuzz supports using ICU to provide Unicode data, by attaching
 * ICU functions to the virtual methods in a #hb_unicode_funcs_t function
 * structure.
 **/

/**
 * hb_icu_script_to_script:
 * @script: The UScriptCode identifier to query
 *
 * Fetches the #hb_script_t script that corresponds to the
 * specified UScriptCode identifier.
 *
 * Return value: the #hb_script_t script found
 *
 **/

hb_script_t
hb_icu_script_to_script (UScriptCode script)
{
  if (unlikely (script == USCRIPT_INVALID_CODE))
    return HB_SCRIPT_INVALID;

  return hb_script_from_string (uscript_getShortName (script), -1);
}

/**
 * hb_icu_script_from_script:
 * @script: The #hb_script_t script to query
 *
 * Fetches the UScriptCode identifier that corresponds to the
 * specified #hb_script_t script.
 *
 * Return value: the UScriptCode identifier found
 *
 **/
UScriptCode
hb_icu_script_from_script (hb_script_t script)
{
  UScriptCode out = USCRIPT_INVALID_CODE;

  if (unlikely (script == HB_SCRIPT_INVALID))
    return out;

  UErrorCode icu_err = U_ZERO_ERROR;
  const unsigned char buf[5] = {HB_UNTAG (script), 0};
  uscript_getCode ((const char *) buf, &out, 1, &icu_err);

  return out;
}


static hb_unicode_combining_class_t
hb_icu_unicode_combining_class (hb_unicode_funcs_t *ufuncs HB_UNUSED,
				hb_codepoint_t      unicode,
				void               *user_data HB_UNUSED)

{
  return (hb_unicode_combining_class_t) u_getCombiningClass (unicode);
}

static hb_unicode_general_category_t
hb_icu_unicode_general_category (hb_unicode_funcs_t *ufuncs HB_UNUSED,
				 hb_codepoint_t      unicode,
				 void               *user_data HB_UNUSED)
{
  switch (u_getIntPropertyValue(unicode, UCHAR_GENERAL_CATEGORY))
  {
  case U_UNASSIGNED:			return HB_UNICODE_GENERAL_CATEGORY_UNASSIGNED;

  case U_UPPERCASE_LETTER:		return HB_UNICODE_GENERAL_CATEGORY_UPPERCASE_LETTER;
  case U_LOWERCASE_LETTER:		return HB_UNICODE_GENERAL_CATEGORY_LOWERCASE_LETTER;
  case U_TITLECASE_LETTER:		return HB_UNICODE_GENERAL_CATEGORY_TITLECASE_LETTER;
  case U_MODIFIER_LETTER:		return HB_UNICODE_GENERAL_CATEGORY_MODIFIER_LETTER;
  case U_OTHER_LETTER:			return HB_UNICODE_GENERAL_CATEGORY_OTHER_LETTER;

  case U_NON_SPACING_MARK:		return HB_UNICODE_GENERAL_CATEGORY_NON_SPACING_MARK;
  case U_ENCLOSING_MARK:		return HB_UNICODE_GENERAL_CATEGORY_ENCLOSING_MARK;
  case U_COMBINING_SPACING_MARK:	return HB_UNICODE_GENERAL_CATEGORY_SPACING_MARK;

  case U_DECIMAL_DIGIT_NUMBER:		return HB_UNICODE_GENERAL_CATEGORY_DECIMAL_NUMBER;
  case U_LETTER_NUMBER:			return HB_UNICODE_GENERAL_CATEGORY_LETTER_NUMBER;
  case U_OTHER_NUMBER:			return HB_UNICODE_GENERAL_CATEGORY_OTHER_NUMBER;

  case U_SPACE_SEPARATOR:		return HB_UNICODE_GENERAL_CATEGORY_SPACE_SEPARATOR;
  case U_LINE_SEPARATOR:		return HB_UNICODE_GENERAL_CATEGORY_LINE_SEPARATOR;
  case U_PARAGRAPH_SEPARATOR:		return HB_UNICODE_GENERAL_CATEGORY_PARAGRAPH_SEPARATOR;

  case U_CONTROL_CHAR:			return HB_UNICODE_GENERAL_CATEGORY_CONTROL;
  case U_FORMAT_CHAR:			return HB_UNICODE_GENERAL_CATEGORY_FORMAT;
  case U_PRIVATE_USE_CHAR:		return HB_UNICODE_GENERAL_CATEGORY_PRIVATE_USE;
  case U_SURROGATE:			return HB_UNICODE_GENERAL_CATEGORY_SURROGATE;


  case U_DASH_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_DASH_PUNCTUATION;
  case U_START_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_OPEN_PUNCTUATION;
  case U_END_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_CLOSE_PUNCTUATION;
  case U_CONNECTOR_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_CONNECT_PUNCTUATION;
  case U_OTHER_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_OTHER_PUNCTUATION;

  case U_MATH_SYMBOL:			return HB_UNICODE_GENERAL_CATEGORY_MATH_SYMBOL;
  case U_CURRENCY_SYMBOL:		return HB_UNICODE_GENERAL_CATEGORY_CURRENCY_SYMBOL;
  case U_MODIFIER_SYMBOL:		return HB_UNICODE_GENERAL_CATEGORY_MODIFIER_SYMBOL;
  case U_OTHER_SYMBOL:			return HB_UNICODE_GENERAL_CATEGORY_OTHER_SYMBOL;

  case U_INITIAL_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_INITIAL_PUNCTUATION;
  case U_FINAL_PUNCTUATION:		return HB_UNICODE_GENERAL_CATEGORY_FINAL_PUNCTUATION;
  }

  return HB_UNICODE_GENERAL_CATEGORY_UNASSIGNED;
}

static hb_codepoint_t
hb_icu_unicode_mirroring (hb_unicode_funcs_t *ufuncs HB_UNUSED,
			  hb_codepoint_t      unicode,
			  void               *user_data HB_UNUSED)
{
  return u_charMirror(unicode);
}

static hb_script_t
hb_icu_unicode_script (hb_unicode_funcs_t *ufuncs HB_UNUSED,
		       hb_codepoint_t      unicode,
		       void               *user_data HB_UNUSED)
{
  UErrorCode status = U_ZERO_ERROR;
  UScriptCode scriptCode = uscript_getScript(unicode, &status);

  if (unlikely (U_FAILURE (status)))
    return HB_SCRIPT_UNKNOWN;

  return hb_icu_script_to_script (scriptCode);
}

static hb_bool_t
hb_icu_unicode_compose (hb_unicode_funcs_t *ufuncs HB_UNUSED,
			hb_codepoint_t      a,
			hb_codepoint_t      b,
			hb_codepoint_t     *ab,
			void               *user_data)
{
  const UNormalizer2 *normalizer = (const UNormalizer2 *) user_data;
  UChar32 ret = unorm2_composePair (normalizer, a, b);
  if (ret < 0) return false;
  *ab = ret;
  return true;
}

static hb_bool_t
hb_icu_unicode_decompose (hb_unicode_funcs_t *ufuncs HB_UNUSED,
			  hb_codepoint_t      ab,
			  hb_codepoint_t     *a,
			  hb_codepoint_t     *b,
			  void               *user_data)
{
  const UNormalizer2 *normalizer = (const UNormalizer2 *) user_data;
  UChar decomposed[4];
  int len;
  UErrorCode icu_err = U_ZERO_ERROR;
  len = unorm2_getRawDecomposition (normalizer, ab, decomposed,
				    ARRAY_LENGTH (decomposed), &icu_err);
  if (U_FAILURE (icu_err) || len < 0) return false;

  len = u_countChar32 (decomposed, len);
  if (len == 1)
  {
    U16_GET_UNSAFE (decomposed, 0, *a);
    *b = 0;
    return *a != ab;
  }
  else if (len == 2)
  {
    len = 0;
    U16_NEXT_UNSAFE (decomposed, len, *a);
    U16_NEXT_UNSAFE (decomposed, len, *b);
  }
  return true;
}


static inline void free_static_icu_funcs ();

static struct hb_icu_unicode_funcs_lazy_loader_t : hb_unicode_funcs_lazy_loader_t<hb_icu_unicode_funcs_lazy_loader_t>
{
  static hb_unicode_funcs_t *create ()
  {
    void *user_data = nullptr;
    UErrorCode icu_err = U_ZERO_ERROR;
    user_data = (void *) unorm2_getNFCInstance (&icu_err);
    assert (user_data);

    hb_unicode_funcs_t *funcs = hb_unicode_funcs_create (nullptr);

    hb_unicode_funcs_set_combining_class_func (funcs, hb_icu_unicode_combining_class, nullptr, nullptr);
    hb_unicode_funcs_set_general_category_func (funcs, hb_icu_unicode_general_category, nullptr, nullptr);
    hb_unicode_funcs_set_mirroring_func (funcs, hb_icu_unicode_mirroring, nullptr, nullptr);
    hb_unicode_funcs_set_script_func (funcs, hb_icu_unicode_script, nullptr, nullptr);
    hb_unicode_funcs_set_compose_func (funcs, hb_icu_unicode_compose, user_data, nullptr);
    hb_unicode_funcs_set_decompose_func (funcs, hb_icu_unicode_decompose, user_data, nullptr);

    hb_unicode_funcs_make_immutable (funcs);

    hb_atexit (free_static_icu_funcs);

    return funcs;
  }
} static_icu_funcs;

static inline
void free_static_icu_funcs ()
{
  static_icu_funcs.free_instance ();
}

/**
 * hb_icu_get_unicode_funcs:
 *
 * Fetches a Unicode-functions structure that is populated
 * with the appropriate ICU function for each method.
 *
 * Return value: (transfer none): a pointer to the #hb_unicode_funcs_t Unicode-functions structure
 *
 * Since: 0.9.38
 **/
hb_unicode_funcs_t *
hb_icu_get_unicode_funcs ()
{
  return static_icu_funcs.get_unconst ();
}

#pragma GCC diagnostic pop

#endif
