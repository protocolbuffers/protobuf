#!/bin/bash

template_package_xml=$1
release_version=$2
protoc_version=$3
release_files=$4
out=$5

date=$(date +%Y-%m-%d)
time=$(date +%H:%M:%S)

php_version_array=(${release_version//RC/ })
api_version=${php_version_array[0]}
if [ ${#php_version_array[@]} -eq 2 ]; then
    rc=${php_version_array[1]}
    stability='beta'
else
    stability='stable'
fi

# A backslash followed by a newline is the portable way to insert a newline in
# a sed replacement. "\n" there is a GNU extension that BSD sed (macOS) lacks.
sed_newline='\
'

files="${sed_newline}"
for file in ${release_files//,/ }; do
  name=$(echo $file | grep .*[^/]\$ | sed -e "s;protobuf-${release_version}/;;")
  if [ ! -z $name ]; then
    if [[ $name =~ LICENSE$ ]]; then
      role='doc'
    else
      role='src'
    fi
    files+="    <file baseinstalldir=\"/\" name=\"${name}\" role=\"${role}\"/>${sed_newline}"
  fi
done

cat $template_package_xml |
sed -e "s;TEMPLATE_DATE;${date};" |
sed -e "s;TEMPLATE_TIME;${time};" |
sed -e "s;TEMPLATE_PHP_RELEASE;${release_version};" |
sed -e "s;TEMPLATE_PHP_API;${api_version};" |
sed -e "s;TEMPLATE_PHP_STABILITY;${stability};g" |
sed -e "s;TEMPLATE_PROTOC_VERSION;${protoc_version//-rc-/-rc};" |
sed -e "s;TEMPLATE_FILES;${files};" > $out
