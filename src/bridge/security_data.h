#ifndef S32_SECURITY_DATA_H
#define S32_SECURITY_DATA_H

#define SEC_OIDS(X) \
    X(CSSMOID_AD_CA_ISSUERS) X(CSSMOID_AD_CA_REPOSITORY) X(CSSMOID_AD_OCSP) X(CSSMOID_AD_TIME_STAMPING) \
    X(CSSMOID_ADC_CERT_POLICY) X(CSSMOID_AliasedEntryName) X(CSSMOID_ANSI_DH_EPHEM) X(CSSMOID_ANSI_DH_EPHEM_SHA1) \
    X(CSSMOID_ANSI_DH_HYBRID_ONEFLOW) X(CSSMOID_ANSI_DH_HYBRID1) X(CSSMOID_ANSI_DH_HYBRID1_SHA1) \
    X(CSSMOID_ANSI_DH_HYBRID2) X(CSSMOID_ANSI_DH_HYBRID2_SHA1) X(CSSMOID_ANSI_DH_ONE_FLOW) \
    X(CSSMOID_ANSI_DH_ONE_FLOW_SHA1) X(CSSMOID_ANSI_DH_PUB_NUMBER) X(CSSMOID_ANSI_DH_STATIC) \
    X(CSSMOID_ANSI_DH_STATIC_SHA1) X(CSSMOID_ANSI_MQV1) X(CSSMOID_ANSI_MQV1_SHA1) X(CSSMOID_ANSI_MQV2) \
    X(CSSMOID_ANSI_MQV2_SHA1) X(CSSMOID_APPLE_ASC) X(CSSMOID_APPLE_CERT_POLICY) X(CSSMOID_APPLE_ECDSA) \
    X(CSSMOID_APPLE_EKU_CODE_SIGNING) X(CSSMOID_APPLE_EKU_CODE_SIGNING_DEV) X(CSSMOID_APPLE_EKU_ICHAT_ENCRYPTION) \
    X(CSSMOID_APPLE_EKU_ICHAT_SIGNING) X(CSSMOID_APPLE_EKU_RESOURCE_SIGNING) X(CSSMOID_APPLE_EKU_SYSTEM_IDENTITY) \
    X(CSSMOID_APPLE_EXTENSION) X(CSSMOID_APPLE_EXTENSION_ADC_APPLE_SIGNING) \
    X(CSSMOID_APPLE_EXTENSION_ADC_DEV_SIGNING) X(CSSMOID_APPLE_EXTENSION_APPLE_SIGNING) \
    X(CSSMOID_APPLE_EXTENSION_CODE_SIGNING) X(CSSMOID_APPLE_EXTENSION_MACAPPSTORE_RECEIPT) X(CSSMOID_APPLE_FEE) \
    X(CSSMOID_APPLE_FEE_MD5) X(CSSMOID_APPLE_FEE_SHA1) X(CSSMOID_APPLE_FEED) X(CSSMOID_APPLE_FEEDEXP) \
    X(CSSMOID_APPLE_ISIGN) X(CSSMOID_APPLE_TP_CODE_SIGN) X(CSSMOID_APPLE_TP_CODE_SIGNING) \
    X(CSSMOID_APPLE_TP_CSR_GEN) X(CSSMOID_APPLE_TP_EAP) X(CSSMOID_APPLE_TP_ICHAT) X(CSSMOID_APPLE_TP_IP_SEC) \
    X(CSSMOID_APPLE_TP_LOCAL_CERT_GEN) X(CSSMOID_APPLE_TP_MACAPPSTORE_RECEIPT) X(CSSMOID_APPLE_TP_PACKAGE_SIGNING) \
    X(CSSMOID_APPLE_TP_PKINIT_CLIENT) X(CSSMOID_APPLE_TP_PKINIT_SERVER) X(CSSMOID_APPLE_TP_RESOURCE_SIGN) \
    X(CSSMOID_APPLE_TP_REVOCATION_CRL) X(CSSMOID_APPLE_TP_REVOCATION_OCSP) X(CSSMOID_APPLE_TP_SMIME) \
    X(CSSMOID_APPLE_TP_SSL) X(CSSMOID_APPLE_TP_SW_UPDATE_SIGNING) X(CSSMOID_APPLE_X509_BASIC) \
    X(CSSMOID_AuthorityInfoAccess) X(CSSMOID_AuthorityKeyIdentifier) X(CSSMOID_AuthorityRevocationList) \
    X(CSSMOID_BasicConstraints) X(CSSMOID_BiometricInfo) X(CSSMOID_BusinessCategory) X(CSSMOID_CACertificate) \
    X(CSSMOID_Certicom) X(CSSMOID_CerticomEllCurve) X(CSSMOID_CertificatePolicies) \
    X(CSSMOID_CertificateRevocationList) X(CSSMOID_CertIssuer) X(CSSMOID_ChallengePassword) X(CSSMOID_ClientAuth) \
    X(CSSMOID_CollectiveFacsimileTelephoneNumber) X(CSSMOID_CollectiveInternationalISDNNumber) \
    X(CSSMOID_CollectiveOrganizationalUnitName) X(CSSMOID_CollectiveOrganizationName) \
    X(CSSMOID_CollectivePhysicalDeliveryOfficeName) X(CSSMOID_CollectivePostalAddress) \
    X(CSSMOID_CollectivePostalCode) X(CSSMOID_CollectivePostOfficeBox) X(CSSMOID_CollectiveStateProvinceName) \
    X(CSSMOID_CollectiveStreetAddress) X(CSSMOID_CollectiveTelephoneNumber) X(CSSMOID_CollectiveTelexNumber) \
    X(CSSMOID_CollectiveTelexTerminalIdentifier) X(CSSMOID_CommonName) X(CSSMOID_ContentType) \
    X(CSSMOID_CounterSignature) X(CSSMOID_CountryName) X(CSSMOID_CrlDistributionPoints) X(CSSMOID_CrlNumber) \
    X(CSSMOID_CrlReason) X(CSSMOID_CrossCertificatePair) X(CSSMOID_CSSMKeyStruct) X(CSSMOID_DeltaCrlIndicator) \
    X(CSSMOID_Description) X(CSSMOID_DestinationIndicator) X(CSSMOID_DH) X(CSSMOID_DistinguishedName) \
    X(CSSMOID_DNQualifier) X(CSSMOID_DOTMAC_CERT) X(CSSMOID_DOTMAC_CERT_EMAIL_ENCRYPT) \
    X(CSSMOID_DOTMAC_CERT_EMAIL_SIGN) X(CSSMOID_DOTMAC_CERT_EXTENSION) X(CSSMOID_DOTMAC_CERT_IDENTITY) \
    X(CSSMOID_DOTMAC_CERT_POLICY) X(CSSMOID_DOTMAC_CERT_REQ) X(CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_FETCH) \
    X(CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_LIST) X(CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_REMOVE) \
    X(CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_STORE) X(CSSMOID_DOTMAC_CERT_REQ_EMAIL_ENCRYPT) \
    X(CSSMOID_DOTMAC_CERT_REQ_EMAIL_SIGN) X(CSSMOID_DOTMAC_CERT_REQ_IDENTITY) \
    X(CSSMOID_DOTMAC_CERT_REQ_SHARED_SERVICES) X(CSSMOID_DOTMAC_CERT_REQ_VALUE_ASYNC) \
    X(CSSMOID_DOTMAC_CERT_REQ_VALUE_HOSTNAME) X(CSSMOID_DOTMAC_CERT_REQ_VALUE_IS_PENDING) \
    X(CSSMOID_DOTMAC_CERT_REQ_VALUE_PASSWORD) X(CSSMOID_DOTMAC_CERT_REQ_VALUE_RENEW) \
    X(CSSMOID_DOTMAC_CERT_REQ_VALUE_USERNAME) X(CSSMOID_DSA) X(CSSMOID_DSA_CMS) X(CSSMOID_DSA_JDK) \
    X(CSSMOID_ECDSA_WithSHA1) X(CSSMOID_ECDSA_WithSHA224) X(CSSMOID_ECDSA_WithSHA256) X(CSSMOID_ECDSA_WithSHA384) \
    X(CSSMOID_ECDSA_WithSHA512) X(CSSMOID_ECDSA_WithSpecified) X(CSSMOID_ecPublicKey) X(CSSMOID_EKU_IPSec) \
    X(CSSMOID_EmailAddress) X(CSSMOID_EmailProtection) X(CSSMOID_EnhancedSearchGuide) \
    X(CSSMOID_ETSI_QCS_QC_COMPLIANCE) X(CSSMOID_ETSI_QCS_QC_LIMIT_VALUE) X(CSSMOID_ETSI_QCS_QC_RETENTION) \
    X(CSSMOID_ETSI_QCS_QC_SSCD) X(CSSMOID_ExtendedCertificateAttributes) X(CSSMOID_ExtendedKeyUsage) \
    X(CSSMOID_ExtendedKeyUsageAny) X(CSSMOID_ExtendedUseCodeSigning) X(CSSMOID_FacsimileTelephoneNumber) \
    X(CSSMOID_GenerationQualifier) X(CSSMOID_GivenName) X(CSSMOID_HoldInstructionCode) X(CSSMOID_HouseIdentifier) \
    X(CSSMOID_Initials) X(CSSMOID_InternationalISDNNumber) X(CSSMOID_InvalidityDate) X(CSSMOID_IssuerAltName) \
    X(CSSMOID_IssuingDistributionPoint) X(CSSMOID_IssuingDistributionPoints) X(CSSMOID_KERBv5_PKINIT_AUTH_DATA) \
    X(CSSMOID_KERBv5_PKINIT_DH_KEY_DATA) X(CSSMOID_KERBv5_PKINIT_KP_CLIENT_AUTH) X(CSSMOID_KERBv5_PKINIT_KP_KDC) \
    X(CSSMOID_KERBv5_PKINIT_RKEY_DATA) X(CSSMOID_KeyUsage) X(CSSMOID_KnowledgeInformation) X(CSSMOID_LocalityName) \
    X(CSSMOID_MACAPPSTORE_CERT_POLICY) X(CSSMOID_MACAPPSTORE_RECEIPT_CERT_POLICY) X(CSSMOID_MD2) \
    X(CSSMOID_MD2WithRSA) X(CSSMOID_MD4) X(CSSMOID_MD4WithRSA) X(CSSMOID_MD5) X(CSSMOID_MD5WithRSA) \
    X(CSSMOID_Member) X(CSSMOID_MessageDigest) X(CSSMOID_MicrosoftSGC) X(CSSMOID_Name) X(CSSMOID_NameConstraints) \
    X(CSSMOID_NetscapeCertSequence) X(CSSMOID_NetscapeCertType) X(CSSMOID_NetscapeSGC) X(CSSMOID_OAEP_ID_PSPECIFIED) \
    X(CSSMOID_OAEP_MGF1) X(CSSMOID_ObjectClass) X(CSSMOID_OCSPSigning) X(CSSMOID_OID_QCS_SYNTAX_V1) \
    X(CSSMOID_OID_QCS_SYNTAX_V2) X(CSSMOID_OrganizationalUnitName) X(CSSMOID_OrganizationName) X(CSSMOID_Owner) \
    X(CSSMOID_PDA_COUNTRY_CITIZEN) X(CSSMOID_PDA_COUNTRY_RESIDENCE) X(CSSMOID_PDA_DATE_OF_BIRTH) \
    X(CSSMOID_PDA_GENDER) X(CSSMOID_PDA_PLACE_OF_BIRTH) X(CSSMOID_PhysicalDeliveryOfficeName) \
    X(CSSMOID_PKCS12_certBag) X(CSSMOID_PKCS12_crlBag) X(CSSMOID_PKCS12_keyBag) \
    X(CSSMOID_PKCS12_pbeWithSHAAnd128BitRC2CBC) X(CSSMOID_PKCS12_pbeWithSHAAnd128BitRC4) \
    X(CSSMOID_PKCS12_pbeWithSHAAnd2Key3DESCBC) X(CSSMOID_PKCS12_pbeWithSHAAnd3Key3DESCBC) \
    X(CSSMOID_PKCS12_pbewithSHAAnd40BitRC2CBC) X(CSSMOID_PKCS12_pbeWithSHAAnd40BitRC4) \
    X(CSSMOID_PKCS12_safeContentsBag) X(CSSMOID_PKCS12_secretBag) X(CSSMOID_PKCS12_shroudedKeyBag) X(CSSMOID_PKCS3) \
    X(CSSMOID_PKCS5_DES_EDE3_CBC) X(CSSMOID_PKCS5_DIGEST_ALG) X(CSSMOID_PKCS5_ENCRYPT_ALG) \
    X(CSSMOID_PKCS5_HMAC_SHA1) X(CSSMOID_PKCS5_PBES2) X(CSSMOID_PKCS5_pbeWithMD2AndDES) \
    X(CSSMOID_PKCS5_pbeWithMD2AndRC2) X(CSSMOID_PKCS5_pbeWithMD5AndDES) X(CSSMOID_PKCS5_pbeWithMD5AndRC2) \
    X(CSSMOID_PKCS5_pbeWithSHA1AndDES) X(CSSMOID_PKCS5_pbeWithSHA1AndRC2) X(CSSMOID_PKCS5_PBKDF2) \
    X(CSSMOID_PKCS5_PBMAC1) X(CSSMOID_PKCS5_RC2_CBC) X(CSSMOID_PKCS5_RC5_CBC) X(CSSMOID_PKCS7_Data) \
    X(CSSMOID_PKCS7_DataWithAttributes) X(CSSMOID_PKCS7_DigestedData) X(CSSMOID_PKCS7_EncryptedData) \
    X(CSSMOID_PKCS7_EncryptedPrivateKeyInfo) X(CSSMOID_PKCS7_EnvelopedData) X(CSSMOID_PKCS7_SignedAndEnvelopedData) \
    X(CSSMOID_PKCS7_SignedData) X(CSSMOID_PKCS9_CertTypes) X(CSSMOID_PKCS9_CrlTypes) X(CSSMOID_PKCS9_FriendlyName) \
    X(CSSMOID_PKCS9_LocalKeyId) X(CSSMOID_PKCS9_SdsiCertificate) X(CSSMOID_PKCS9_X509Certificate) \
    X(CSSMOID_PKCS9_X509Crl) X(CSSMOID_PKIX_OCSP) X(CSSMOID_PKIX_OCSP_ARCHIVE_CUTOFF) X(CSSMOID_PKIX_OCSP_BASIC) \
    X(CSSMOID_PKIX_OCSP_CRL) X(CSSMOID_PKIX_OCSP_NOCHECK) X(CSSMOID_PKIX_OCSP_NONCE) X(CSSMOID_PKIX_OCSP_RESPONSE) \
    X(CSSMOID_PKIX_OCSP_SERVICE_LOCATOR) X(CSSMOID_PolicyConstraints) X(CSSMOID_PolicyMappings) \
    X(CSSMOID_PostalAddress) X(CSSMOID_PostalCode) X(CSSMOID_PostOfficeBox) X(CSSMOID_PreferredDeliveryMethod) \
    X(CSSMOID_PresentationAddress) X(CSSMOID_PrivateKeyUsagePeriod) X(CSSMOID_ProtocolInformation) \
    X(CSSMOID_QC_Statements) X(CSSMOID_QT_CPS) X(CSSMOID_QT_UNOTICE) X(CSSMOID_RegisteredAddress) \
    X(CSSMOID_RoleOccupant) X(CSSMOID_RSA) X(CSSMOID_RSAWithOAEP) X(CSSMOID_SearchGuide) X(CSSMOID_secp112r1) \
    X(CSSMOID_secp112r2) X(CSSMOID_secp128r1) X(CSSMOID_secp128r2) X(CSSMOID_secp160k1) X(CSSMOID_secp160r1) \
    X(CSSMOID_secp160r2) X(CSSMOID_secp192k1) X(CSSMOID_secp192r1) X(CSSMOID_secp224k1) X(CSSMOID_secp224r1) \
    X(CSSMOID_secp256k1) X(CSSMOID_secp256r1) X(CSSMOID_secp384r1) X(CSSMOID_secp521r1) X(CSSMOID_sect113r1) \
    X(CSSMOID_sect113r2) X(CSSMOID_sect131r1) X(CSSMOID_sect131r2) X(CSSMOID_sect163k1) X(CSSMOID_sect163r1) \
    X(CSSMOID_sect163r2) X(CSSMOID_sect193r1) X(CSSMOID_sect193r2) X(CSSMOID_sect233k1) X(CSSMOID_sect233r1) \
    X(CSSMOID_sect239k1) X(CSSMOID_sect283k1) X(CSSMOID_sect283r1) X(CSSMOID_sect409k1) X(CSSMOID_sect409r1) \
    X(CSSMOID_sect571k1) X(CSSMOID_sect571r1) X(CSSMOID_SeeAlso) X(CSSMOID_SerialNumber) X(CSSMOID_ServerAuth) \
    X(CSSMOID_SHA1) X(CSSMOID_SHA1WithDSA) X(CSSMOID_SHA1WithDSA_CMS) X(CSSMOID_SHA1WithDSA_JDK) \
    X(CSSMOID_SHA1WithRSA) X(CSSMOID_SHA1WithRSA_OIW) X(CSSMOID_SHA224) X(CSSMOID_SHA224WithRSA) X(CSSMOID_SHA256) \
    X(CSSMOID_SHA256WithRSA) X(CSSMOID_SHA384) X(CSSMOID_SHA384WithRSA) X(CSSMOID_SHA512) X(CSSMOID_SHA512WithRSA) \
    X(CSSMOID_SigningTime) X(CSSMOID_StateProvinceName) X(CSSMOID_StreetAddress) X(CSSMOID_SubjectAltName) \
    X(CSSMOID_SubjectDirectoryAttributes) X(CSSMOID_SubjectEmailAddress) X(CSSMOID_SubjectInfoAccess) \
    X(CSSMOID_SubjectKeyIdentifier) X(CSSMOID_SubjectPicture) X(CSSMOID_SubjectSignatureBitmap) \
    X(CSSMOID_SupportedApplicationContext) X(CSSMOID_Surname) X(CSSMOID_TelephoneNumber) X(CSSMOID_TelexNumber) \
    X(CSSMOID_TelexTerminalIdentifier) X(CSSMOID_TimeStamping) X(CSSMOID_Title) X(CSSMOID_UniqueIdentifier) \
    X(CSSMOID_UniqueMember) X(CSSMOID_UnstructuredAddress) X(CSSMOID_UnstructuredName) X(CSSMOID_UseExemptions) \
    X(CSSMOID_UserCertificate) X(CSSMOID_UserPassword) X(CSSMOID_X_121Address) \
    X(CSSMOID_X509V1CertificateIssuerUniqueId) X(CSSMOID_X509V1CertificateSubjectUniqueId) \
    X(CSSMOID_X509V1CRLIssuerNameCStruct) X(CSSMOID_X509V1CRLIssuerNameLDAP) X(CSSMOID_X509V1CRLIssuerStruct) \
    X(CSSMOID_X509V1CRLNextUpdate) X(CSSMOID_X509V1CRLNumberOfRevokedCertEntries) \
    X(CSSMOID_X509V1CRLRevokedCertificatesCStruct) X(CSSMOID_X509V1CRLRevokedCertificatesStruct) \
    X(CSSMOID_X509V1CRLRevokedEntryCStruct) X(CSSMOID_X509V1CRLRevokedEntryRevocationDate) \
    X(CSSMOID_X509V1CRLRevokedEntrySerialNumber) X(CSSMOID_X509V1CRLRevokedEntryStruct) \
    X(CSSMOID_X509V1CRLThisUpdate) X(CSSMOID_X509V1IssuerName) X(CSSMOID_X509V1IssuerNameCStruct) \
    X(CSSMOID_X509V1IssuerNameLDAP) X(CSSMOID_X509V1IssuerNameStd) X(CSSMOID_X509V1SerialNumber) \
    X(CSSMOID_X509V1Signature) X(CSSMOID_X509V1SignatureAlgorithm) X(CSSMOID_X509V1SignatureAlgorithmParameters) \
    X(CSSMOID_X509V1SignatureAlgorithmTBS) X(CSSMOID_X509V1SignatureCStruct) X(CSSMOID_X509V1SignatureStruct) \
    X(CSSMOID_X509V1SubjectName) X(CSSMOID_X509V1SubjectNameCStruct) X(CSSMOID_X509V1SubjectNameLDAP) \
    X(CSSMOID_X509V1SubjectNameStd) X(CSSMOID_X509V1SubjectPublicKey) X(CSSMOID_X509V1SubjectPublicKeyAlgorithm) \
    X(CSSMOID_X509V1SubjectPublicKeyAlgorithmParameters) X(CSSMOID_X509V1SubjectPublicKeyCStruct) \
    X(CSSMOID_X509V1ValidityNotAfter) X(CSSMOID_X509V1ValidityNotBefore) X(CSSMOID_X509V1Version) \
    X(CSSMOID_X509V2CRLAllExtensionsCStruct) X(CSSMOID_X509V2CRLAllExtensionsStruct) \
    X(CSSMOID_X509V2CRLExtensionCritical) X(CSSMOID_X509V2CRLExtensionId) X(CSSMOID_X509V2CRLExtensionType) \
    X(CSSMOID_X509V2CRLNumberOfExtensions) X(CSSMOID_X509V2CRLRevokedEntryAllExtensionsCStruct) \
    X(CSSMOID_X509V2CRLRevokedEntryAllExtensionsStruct) X(CSSMOID_X509V2CRLRevokedEntryExtensionCritical) \
    X(CSSMOID_X509V2CRLRevokedEntryExtensionId) X(CSSMOID_X509V2CRLRevokedEntryExtensionType) \
    X(CSSMOID_X509V2CRLRevokedEntryExtensionValue) X(CSSMOID_X509V2CRLRevokedEntryNumberOfExtensions) \
    X(CSSMOID_X509V2CRLRevokedEntrySingleExtensionCStruct) X(CSSMOID_X509V2CRLRevokedEntrySingleExtensionStruct) \
    X(CSSMOID_X509V2CRLSignedCrlCStruct) X(CSSMOID_X509V2CRLSignedCrlStruct) \
    X(CSSMOID_X509V2CRLSingleExtensionCStruct) X(CSSMOID_X509V2CRLSingleExtensionStruct) \
    X(CSSMOID_X509V2CRLTbsCertListCStruct) X(CSSMOID_X509V2CRLTbsCertListStruct) X(CSSMOID_X509V2CRLVersion) \
    X(CSSMOID_X509V3Certificate) X(CSSMOID_X509V3CertificateCStruct) X(CSSMOID_X509V3CertificateExtensionCritical) \
    X(CSSMOID_X509V3CertificateExtensionCStruct) X(CSSMOID_X509V3CertificateExtensionId) \
    X(CSSMOID_X509V3CertificateExtensionsCStruct) X(CSSMOID_X509V3CertificateExtensionsStruct) \
    X(CSSMOID_X509V3CertificateExtensionStruct) X(CSSMOID_X509V3CertificateExtensionType) \
    X(CSSMOID_X509V3CertificateExtensionValue) X(CSSMOID_X509V3CertificateNumberOfExtensions) \
    X(CSSMOID_X509V3SignedCertificate) X(CSSMOID_X509V3SignedCertificateCStruct) X(CSSMOID_X9_62) \
    X(CSSMOID_X9_62_C_TwoCurve) X(CSSMOID_X9_62_EllCurve) X(CSSMOID_X9_62_FieldType) X(CSSMOID_X9_62_PrimeCurve) \
    X(CSSMOID_X9_62_PubKeyType) X(CSSMOID_X9_62_SigType)

#define SEC_GUIDS(X) \
    X(gGuidAppleCSP) X(gGuidAppleCSPDL) X(gGuidAppleDotMacDL) X(gGuidAppleDotMacTP) X(gGuidAppleFileDL) \
    X(gGuidAppleLDAPDL) X(gGuidAppleSdCSPDL) X(gGuidAppleX509CL) X(gGuidAppleX509TP) X(gGuidCssm)

#define SEC_STRINGS(X) \
    X(kSecAttrAccessGroup) X(kSecAttrAccount) X(kSecAttrAddress) X(kSecAttrAFPServerSignature) X(kSecAttrAlias) \
    X(kSecAttrApplicationLabel) X(kSecAttrApplicationTag) X(kSecAttrAuthenticationType) \
    X(kSecAttrAuthenticationTypeDefault) X(kSecAttrAuthenticationTypeDPA) X(kSecAttrAuthenticationTypeHTMLForm) \
    X(kSecAttrAuthenticationTypeHTTPBasic) X(kSecAttrAuthenticationTypeHTTPDigest) X(kSecAttrAuthenticationTypeMSN) \
    X(kSecAttrAuthenticationTypeNTLM) X(kSecAttrAuthenticationTypeRPA) X(kSecAttrCanDecrypt) X(kSecAttrCanDerive) \
    X(kSecAttrCanEncrypt) X(kSecAttrCanSign) X(kSecAttrCanSignRecover) X(kSecAttrCanUnwrap) X(kSecAttrCanVerify) \
    X(kSecAttrCanVerifyRecover) X(kSecAttrCanWrap) X(kSecAttrCertificateEncoding) X(kSecAttrCertificateType) \
    X(kSecAttrComment) X(kSecAttrCreationDate) X(kSecAttrCreator) X(kSecAttrCRLEncoding) X(kSecAttrCRLType) \
    X(kSecAttrDescription) X(kSecAttrEffectiveKeySize) X(kSecAttrEndDate) X(kSecAttrGeneric) \
    X(kSecAttrHasCustomIcon) X(kSecAttrIsExtractable) X(kSecAttrIsInvisible) X(kSecAttrIsModifiable) \
    X(kSecAttrIsNegative) X(kSecAttrIsPermanent) X(kSecAttrIsPrivate) X(kSecAttrIsSensitive) X(kSecAttrIssuer) \
    X(kSecAttrKeyClass) X(kSecAttrKeyClassPrivate) X(kSecAttrKeyClassPublic) X(kSecAttrKeyClassSymmetric) \
    X(kSecAttrKeyCreator) X(kSecAttrKeySizeInBits) X(kSecAttrKeyType) X(kSecAttrKeyTypeRSA) X(kSecAttrLabel) \
    X(kSecAttrModificationDate) X(kSecAttrPath) X(kSecAttrPort) X(kSecAttrProtocol) X(kSecAttrProtocolAFP) \
    X(kSecAttrProtocolAppleTalk) X(kSecAttrProtocolDAAP) X(kSecAttrProtocolEPPC) X(kSecAttrProtocolFTP) \
    X(kSecAttrProtocolFTPAccount) X(kSecAttrProtocolFTPProxy) X(kSecAttrProtocolFTPS) X(kSecAttrProtocolHTTP) \
    X(kSecAttrProtocolHTTPProxy) X(kSecAttrProtocolHTTPS) X(kSecAttrProtocolHTTPSProxy) X(kSecAttrProtocolIMAP) \
    X(kSecAttrProtocolIMAPS) X(kSecAttrProtocolIPP) X(kSecAttrProtocolIRC) X(kSecAttrProtocolIRCS) \
    X(kSecAttrProtocolLDAP) X(kSecAttrProtocolLDAPS) X(kSecAttrProtocolNNTP) X(kSecAttrProtocolNNTPS) \
    X(kSecAttrProtocolPOP3) X(kSecAttrProtocolPOP3S) X(kSecAttrProtocolRTSP) X(kSecAttrProtocolRTSPProxy) \
    X(kSecAttrProtocolSMB) X(kSecAttrProtocolSMTP) X(kSecAttrProtocolSOCKS) X(kSecAttrProtocolSSH) \
    X(kSecAttrProtocolTelnet) X(kSecAttrProtocolTelnetS) X(kSecAttrPublicKeyHash) X(kSecAttrScriptCode) \
    X(kSecAttrSecurityDomain) X(kSecAttrSerialNumber) X(kSecAttrServer) X(kSecAttrService) X(kSecAttrStartDate) \
    X(kSecAttrSubject) X(kSecAttrSubjectKeyID) X(kSecAttrType) X(kSecAttrVolume) X(kSecAttrWasAlwaysSensitive) \
    X(kSecAttrWasNeverExtractable) X(kSecCFErrorGuestAttributes) X(kSecCFErrorInfoPlist) X(kSecCFErrorPattern) \
    X(kSecCFErrorRequirementSyntax) X(kSecCFErrorResourceAdded) X(kSecCFErrorResourceAltered) \
    X(kSecCFErrorResourceMissing) X(kSecCFErrorResourceSeal) X(kSecClass) X(kSecClassAppleSharePassword) \
    X(kSecClassCertificate) X(kSecClassGenericPassword) X(kSecClassIdentity) X(kSecClassInternetPassword) \
    X(kSecClassKey) X(kSecCodeInfoCertificates) X(kSecCodeInfoChangedFiles) X(kSecCodeInfoCMS) \
    X(kSecCodeInfoCodeDirectory) X(kSecCodeInfoCodeOffset) X(kSecCodeInfoDesignatedRequirement) \
    X(kSecCodeInfoEntitlements) X(kSecCodeInfoFormat) X(kSecCodeInfoIdentifier) \
    X(kSecCodeInfoImplicitDesignatedRequirement) X(kSecCodeInfoMainExecutable) X(kSecCodeInfoPList) \
    X(kSecCodeInfoRequirementData) X(kSecCodeInfoRequirements) X(kSecCodeInfoResourceDirectory) \
    X(kSecCodeInfoSource) X(kSecCodeInfoStatus) X(kSecCodeInfoTime) X(kSecCodeInfoTrust) X(kSecCodeInfoUnique) \
    X(kSecCodeSignerApplicationData) X(kSecCodeSignerDetached) X(kSecCodeSignerDryRun) X(kSecCodeSignerEntitlements) \
    X(kSecCodeSignerFlags) X(kSecCodeSignerIdentifier) X(kSecCodeSignerIdentifierPrefix) X(kSecCodeSignerIdentity) \
    X(kSecCodeSignerPageSize) X(kSecCodeSignerRequirements) X(kSecCodeSignerResourceRules) \
    X(kSecCodeSignerSigningTime) X(kSecGuestAttributeCanonical) X(kSecGuestAttributeHash) \
    X(kSecGuestAttributeMachPort) X(kSecGuestAttributePid) X(kSecIdentityDomainDefault) \
    X(kSecIdentityDomainKerberosKDC) X(kSecMatchCaseInsensitive) X(kSecMatchEmailAddressIfPresent) \
    X(kSecMatchIssuers) X(kSecMatchItemList) X(kSecMatchLimit) X(kSecMatchLimitAll) X(kSecMatchLimitOne) \
    X(kSecMatchPolicy) X(kSecMatchSearchList) X(kSecMatchSubjectContains) X(kSecMatchTrustedOnly) \
    X(kSecMatchValidOnDate) X(kSecPrivateKeyAttrs) X(kSecPublicKeyAttrs) X(kSecReturnAttributes) X(kSecReturnData) \
    X(kSecReturnPersistentRef) X(kSecReturnRef) X(kSecUseItemList) X(kSecUseKeychain) X(kSecValueData) \
    X(kSecValuePersistentRef) X(kSecValueRef)

#endif
