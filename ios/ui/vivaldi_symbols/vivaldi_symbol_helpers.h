// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_VIVALDI_SYMBOLS_VIVALDI_SYMBOL_HELPERS_H_
#define IOS_UI_VIVALDI_SYMBOLS_VIVALDI_SYMBOL_HELPERS_H_

#import <UIKit/UIKit.h>

#ifdef __cplusplus

UIImage* DefaultSymbolWithConfiguration(NSString* symbol_name,
                                        UIImageConfiguration* configuration);
UIImage* CustomSymbolWithConfiguration(NSString* symbol_name,
                                       UIImageConfiguration* configuration);
UIImage* DefaultSymbolWithPointSize(NSString* symbol_name, CGFloat point_size);
UIImage* CustomSymbolWithPointSize(NSString* symbol_name, CGFloat point_size);
UIImage* CustomSymbolTemplateWithPointSize(NSString* symbol_name,
                                           CGFloat point_size);
UIImage* DefaultSymbolTemplateWithPointSize(NSString* symbol_name,
                                            CGFloat point_size);

#endif  // __cplusplus

#endif  // IOS_UI_VIVALDI_SYMBOLS_VIVALDI_SYMBOL_HELPERS_H_
