import re
import sys
import yaml_custom as yaml
from cpp_generator import *

INCLUDE_FILENAMES = ['game/bot_rules.h']
    
def parse_bot_condition(value):
    match = re.match(
        r'^\s*(\w+)' # condition_name
        r'(?:\s*\((.+)\))?\s*$', # condition_args
        value
    )
    if not match:
        raise RuntimeError(f'Invalid condition string: {value}')
    
    rule_name = match.group(1)
    rule_args = match.group(2)
    return CppStatic(f'BOT_CONDITION({rule_name})', (CppLiteral(rule_args),) if rule_args else ())

def parse_bot_rule(value):
    match = re.match(
        r'^\s*(\w+)' # rule_name
        r'(?:\s*\((.+)\))?\s*$', # rule_args
        value
    )
    if not match:
        raise RuntimeError(f'Invalid rule string: {value}')
    
    rule_name = match.group(1)
    rule_args = match.group(2)
    return CppStatic(f'BOT_RULE({rule_name})', (CppLiteral(rule_args),) if rule_args else ())

def parse_conditional_bot_rule(value):
    return CppObject(
        condition = parse_bot_condition(value['condition']),
        rules = CppStatic('bot_rule', [parse_bot_rule(rule) for rule in value['rules']])
    )

def parse_file(data):
    return CppDeclaration(
        object_name='const bot_settings_t bot_settings',
        object_value=CppObject(
            max_retries = data['max_retries'],
            bypass_retries = data['bypass_retries'],
            rules = CppStatic('bot_conditional_rules', [parse_conditional_bot_rule(value) for value in data['rules']]),
        ),
        namespace_name='banggame'
    )

if __name__ == '__main__':
    if len(sys.argv) < 3:
        print(f'Usage: {sys.argv[0]} bot_settings.yml bot_settings.cpp')
        sys.exit(1)

    with open(sys.argv[1], 'r', encoding='utf8') as file:
        bot_settings = parse_file(yaml.safe_load(file)['settings'])
    
    if sys.argv[2] == '-':
        print_cpp_file(bot_settings, include_filenames=INCLUDE_FILENAMES, file=sys.stdout)
    else:
        with open(sys.argv[2], 'w', encoding='utf8') as file:
            print_cpp_file(bot_settings, include_filenames=INCLUDE_FILENAMES, file=file)