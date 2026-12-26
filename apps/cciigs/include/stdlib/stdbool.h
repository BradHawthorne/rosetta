/* stdbool.h - Boolean type for C99/C11 */
/* C23 makes bool/true/false keywords; this header is for C99/C11 compatibility */
#ifndef _STDBOOL_H
#define _STDBOOL_H

#ifndef __bool_true_false_are_defined

#define bool    _Bool
#define true    1
#define false   0

#define __bool_true_false_are_defined   1

#endif /* __bool_true_false_are_defined */

#endif /* _STDBOOL_H */
